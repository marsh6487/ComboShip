// Shared host-local resolver. The including TU supplies its own resource types,
// registered skeletons, native MtxF ABI and PlayerFlexSkin_Load function.
#include "PlayerFlexSkin.h"
#include "PlayerFlexSkinPolicy.h"
#include "PlayerSkinVolume.h"
#include "PlayerSkinSource.h"
#include "PlayerSkinFrameInterpolation.hpp"
#include <fast/resource/type/Vertex.h>
#include <ship/resource/type/Blob.h>
#include <ship/utils/StrHash64.h>
#include "PlayerSpringMotion.h"
#include <cstdio>
#include <memory>
#include <map>
#include <tuple>

namespace {
struct PlayerSkinVolumeRow {
    std::array<float, 3> pivot{};
    float strength = 0.f;
};

struct PlayerSkinSourceReference {
    size_t instruction;
    unsigned buffer, offset;
};
struct PlayerSkinSourceCommands {
    std::vector<Gfx> instructions;
    std::vector<PlayerSkinSourceReference> references;
};
struct PlayerSkinSourceBuffer {
    std::vector<Vtx> original;
    PlayerSkinSourceCommands commands;
};
using PlayerSkinBindVertex = std::pair<uint16_t, std::array<int8_t, 3>>;
struct PlayerSkinSourcePlan {
    PlayerSkinSource::Plan plan;
    std::array<PlayerSkinSourceCommands, 32> limbs;
    std::vector<PlayerSkinSourceBuffer> buffers;
    std::vector<PlayerSkinBindVertex> bindVertices;
    Combo::PlayerSkinFrameInterpolation<Vtx>::VertexSlots vertexSlots;
    std::vector<uint8_t> used;
    std::array<bool, PlayerSkinSource::MaxBones> usedBones{};
    std::vector<PlayerSkinSource::Binding> springs;
    std::vector<std::array<s16, 3>> roundedPositions;
    std::vector<PlayerSkinSource::Quat> directions;
};

// The renderer consumes each set of vertices and commands in the same two
// graphics-pool generations as its native matrices. Multiple draws appended
// to one generation get independent memory, so earlier commands remain valid.
struct PlayerSkinSourceFrame {
    std::array<std::vector<Gfx>, 32> limbs;
    std::vector<std::vector<Gfx>> meshes;
    std::vector<std::vector<Vtx>> vertices;
    std::vector<Vtx> pose;
};
struct PlayerSkinSourcePool {
    const GraphicsContext* graphics = nullptr;
    u32 generation = 0;
    size_t used = 0;
    std::vector<std::unique_ptr<PlayerSkinSourceFrame>> draws;
};
std::array<PlayerSkinSourcePool, 2> playerSkinSourcePools;
inline constexpr size_t PlayerSkinSourceMaxDraws = 8;

struct PlayerSkinEntry {
    std::shared_ptr<SOH::Array> resource;
    std::shared_ptr<SOH::Skeleton> skeleton;
    PlayerFlexSkin::Plan plan;
    std::array<std::shared_ptr<Fast::DisplayList>, 32> limbs;
    std::optional<PlayerSpringMotion::Profile> springs;
    std::vector<PlayerSkinVolumeRow> volume;
    std::unique_ptr<PlayerSkinSourcePlan> source;
    std::array<std::shared_ptr<Fast::DisplayList>, 32> rigid;
    bool gerudoPoc14 = false;
};
std::map<std::tuple<std::string, uintptr_t, uintptr_t, bool>, PlayerSkinEntry> playerSkinCache;
struct PlayerSkinSpringState {
    const PlayerSkinEntry* entry = nullptr;
    const PlayState* play = nullptr;
    const void* actor = nullptr;
    s16 scene = 0;
    u32 frame = 0;
    std::array<PlayerSpringMotion::State, PlayerSpringMotion::MaxSprings> states{};
};
PlayerSkinSpringState playerSprings;
std::map<const Actor*, PlayerSkinSpringState> npcSprings;

std::optional<PlayerSpringMotion::Profile> PlayerSkinLoadSprings(const std::string& path,
                                                               const PlayerFlexSkin::Plan& plan,
                                                               const std::vector<uint16_t>& palette, bool exact) {
    auto resource = std::dynamic_pointer_cast<SOH::Array>(PlayerFlexSkin_Load(path, exact));
    constexpr auto headerLimit = PlayerSpringMotion::HeaderWords +
                                 PlayerSpringMotion::MaxSprings * PlayerSpringMotion::SpringWords;
    if (!resource || resource->ArrayType != SOH::ArrayResourceType::Scalar ||
        resource->ArrayScalarType != SOH::ScalarType::ZSCALAR_U16 || resource->ArrayCount != resource->Scalars.size() ||
        resource->Scalars.size() > headerLimit + plan.blends.size() * PlayerSpringMotion::BindingWords)
        return {};

    std::vector<uint16_t> words;
    words.reserve(resource->Scalars.size());
    for (const auto& scalar : resource->Scalars)
        words.push_back(scalar.u16);
    return PlayerSpringMotion::Decode(words, PlayerSpringMotion::PaletteFingerprint(palette), plan.inverse.size(),
                                      plan.blends.size());
}

std::vector<PlayerSkinVolumeRow> PlayerSkinLoadVolume(const std::string& path, const PlayerFlexSkin::Plan& plan,
                                                     const std::vector<uint16_t>& palette) {
    auto resource = std::dynamic_pointer_cast<SOH::Array>(PlayerFlexSkin_Load(path));
    if (!resource || resource->ArrayType != SOH::ArrayResourceType::Scalar ||
        resource->ArrayScalarType != SOH::ScalarType::ZSCALAR_U16 || resource->ArrayCount != resource->Scalars.size())
        return {};
    const auto& words = resource->Scalars;
    const uint32_t fingerprint = PlayerSpringMotion::PaletteFingerprint(palette);
    if (words.size() < 5 || words[0].u16 != 0x5650 || words[1].u16 != 1 ||
        words[2].u16 != (fingerprint & 0xffff) || words[3].u16 != (fingerprint >> 16) ||
        words.size() != 5 + size_t(words[4].u16) * 2 || words[4].u16 > plan.blends.size())
        return {};
    std::vector<PlayerSkinVolumeRow> corrections(plan.blends.size());
    for (size_t at = 5; at < words.size(); at += 2) {
        const auto index = words[at].u16;
        const auto strength = words[at + 1].u16;
        if (index >= corrections.size() || strength == 0 || strength > 100 || corrections[index].strength != 0.f)
            return {};
        const auto blend = plan.blends[index];
        if (blend.a == blend.b)
            return {};
        // The second influence is the child for the authored two-bone rows.
        // Its inverse bind maps the joint pivot onto local origin. The bind
        // rotations are orthonormal, so R^T recovers the pivot translation.
        const auto& inverse = plan.inverse[blend.b];
        PlayerSkinVolumeRow& row = corrections[index];
        for (int axis = 0; axis < 3; ++axis)
            row.pivot[axis] = -PlayerSkinVolume_Dot(&inverse[axis * 4], &inverse[12]);
        row.strength = strength / 100.f;
    }
    return corrections;
}

// The source format uses the same 16-byte OARR/v0 archive records on both
// hosts, even where the native Vtx struct holds padded s32 positions.
std::optional<PlayerSkinSourceCommands> PlayerSkinReadSourceList(const Fast::DisplayList& display, bool wrapper,
                                                                 const std::map<uint64_t, unsigned>& meshIds,
                                                                 uint64_t vertexHash, unsigned vertexCount,
                                                                 uint64_t materialHash, unsigned bufferId,
                                                                 bool gerudoPoc14 = false) {
    constexpr unsigned MaxInstructions = 100000;
    const auto& words = display.Instructions;
    if (display.UCode != ucode_f3dex2 || words.empty() || words.size() > MaxInstructions)
        return {};
    PlayerSkinSourceCommands result;
    result.instructions.reserve(words.size());
    for (size_t i = 0; i < words.size(); ++i) {
        const unsigned opcode = words[i].words.w0 >> 24;
        Gfx command = words[i];
#ifdef USE_GBI_TRACE
        command.words.trace = {};
#endif
        if (opcode == 0x20 || opcode == 0x31 || opcode == 0x32 || opcode == 0x33) {
            if (++i >= words.size())
                return {};
            const uint64_t hash = uint64_t(words[i].words.w0) << 32 | uint32_t(words[i].words.w1);
            if (opcode == 0x33)
                continue; // Debug marker.
            if (opcode == 0x31) {
                if ((command.words.w0 & 0x00FFFFFF) || command.words.w1)
                    return {};
                if (wrapper) {
                    const auto child = meshIds.find(hash);
                    if (child == meshIds.end())
                        return {};
                    result.references.push_back({ result.instructions.size(), child->second, 0 });
                    command.words.w0 = 0xDE000000;
                } else {
                    if (!materialHash || hash != materialHash)
                        return {};
                    result.instructions.push_back(command);
                    result.instructions.push_back(words[i]);
                    continue;
                }
            } else if (opcode == 0x32) {
                const unsigned count = (command.words.w0 >> 12) & 0xFF;
                const unsigned end = (command.words.w0 >> 1) & 0x7F;
                const size_t offset = command.words.w1 / 16;
                if (wrapper || hash != vertexHash || command.words.w1 % 16 || !count || end < count || end > 64 ||
                    offset > vertexCount || count > vertexCount - offset)
                    return {};
                result.references.push_back({ result.instructions.size(), bufferId, static_cast<unsigned>(offset) });
                command.words.w0 = (command.words.w0 & 0x00FFFFFF) | 0x48000000; // G_VTX_WIDE
            } else {
                if (wrapper)
                    return {};
                result.instructions.push_back(command);
                result.instructions.push_back(words[i]);
                continue;
            }
        } else if (opcode == 0xFD && gerudoPoc14 && !wrapper && command.words.w0 == 0xFD1801FF &&
                   (command.words.w1 == 0x08000001 || command.words.w1 == 0x09000001)) {
            // Gerudo face charts use the host-bound native eye and mouth segments.
        } else if (opcode == 0xDA) {
            // The exact skin draws in waist slot zero and restores one of the
            // 18 ordinary Link matrices on return.
            if (command.words.w0 != 0xDA380003 || command.words.w1 < 0x0D000001 ||
                command.words.w1 >= 0x0D000001 + 18*64 || (command.words.w1 - 0x0D000001) % 64)
                return {};
        } else if (opcode == 0xDF) {
            if (i + 1 != words.size() || result.references.empty())
                return {};
            result.instructions.push_back(command);
            return result;
        } else if (wrapper || (opcode != 0x05 && opcode != 0x06 && opcode != 0x39 && opcode != 0xD7 && opcode != 0xD9 &&
                               opcode != 0xE2 && opcode != 0xE3 && opcode != 0xE6 && opcode != 0xE7 && opcode != 0xF2 &&
                               opcode != 0xF4 && opcode != 0xF5 && opcode != 0xFA && opcode != 0xFC)) {
            return {};
        }
        result.instructions.push_back(command);
    }
    return {};
}

uint64_t PlayerSkinSourceMaterial(const std::string& path, const std::string& root) {
    if (path.find("/Cosmetics/Skin/") == std::string::npos)
        return 0;
    const size_t slash = path.rfind('/');
    const size_t separator = path.find('_', slash + 1);
    if (separator == std::string::npos)
        return 0;
    const auto material = root + "Cosmetics/Materials/" + path.substr(separator + 1);
    const auto dl = std::dynamic_pointer_cast<Fast::DisplayList>(PlayerFlexSkin_Load(material));
    // The editor's live prim color stays hash-linked. It must be the ordinary
    // color-only companion with no geometry or further display-list calls.
    if (!dl || dl->Instructions.size() != 2 || dl->Instructions[0].words.w0 >> 24 != 0xFA ||
        dl->Instructions[1].words.w0 >> 24 != 0xDF)
        return 0;
    return CRC64(material.c_str());
}

std::unique_ptr<PlayerSkinSourcePlan> PlayerSkinLoadSource(const std::string& path, const PlayerSkinEntry& entry,
                                                        unsigned limbCount) {
    if (entry.plan.inverse.size() != 18)
        return nullptr;
    const auto folder = path + "/Skin/Source/";
    const auto resource = std::dynamic_pointer_cast<Ship::Blob>(PlayerFlexSkin_Load(folder + "Weights"));
    if (!resource)
        return nullptr;
    auto decoded = PlayerSkinSource::Decode(PlayerSkinSource::Payload(resource->Data), entry.plan.inverse,
                                           "__OTR__" + folder);
    if (!decoded)
        return nullptr;

    auto source = std::make_unique<PlayerSkinSourcePlan>();
    const size_t count = decoded->vertices.size();
    source->used.resize(count);
    source->roundedPositions.resize(count);
    source->directions.resize(count);
    const auto springBlob = std::dynamic_pointer_cast<Ship::Blob>(PlayerFlexSkin_Load(folder + "Springs"));
    if (springBlob) {
        const auto springs = PlayerSkinSource::Payload(springBlob->Data);
        if (!entry.springs || springs.size() != count * 2)
            return nullptr;
        for (size_t i = 0; i < count; ++i) {
            const auto index = springs[i * 2], amount = springs[i * 2 + 1];
            if (index >= entry.springs->springs.size() || amount > 100)
                return nullptr;
            source->springs.push_back({ index, amount });
        }
    }

    const auto separator = path.rfind('/');
    const auto root = separator == std::string::npos ? std::string{} : path.substr(0, separator + 1);
    std::map<uint64_t, unsigned> meshIds;
    std::map<PlayerSkinBindVertex, unsigned> poseSlots;
    for (const auto& binding : decoded->buffers) {
        const auto vertexPath = binding.name.substr(7);
        const auto meshPath = vertexPath.substr(0, vertexPath.size() - std::strlen("/Vertices"));
        auto vertices = PlayerFlexSkin_Load(vertexPath);
        const auto* format = dynamic_cast<const Fast::IVertexSource*>(vertices.get());
        if (!format || format->GetVertexRecordSize() != 16 ||
            vertices->GetPointerSize() != binding.count * sizeof(Vtx))
            return nullptr;
        const auto* original = static_cast<const Vtx*>(vertices->GetRawPointer());
        if (!original)
            return nullptr;
        auto& slots = source->vertexSlots.emplace_back();
        slots.reserve(binding.count);
        for (size_t i = 0; i < binding.count; ++i) {
            const auto& vertex = original[i].n;
            const auto index = vertex.flag;
            if (index >= count)
                return nullptr;
            source->used[index] = 1;
            // UV seams and cosmetic overlays can share a pose while retaining their own vertex attributes.
            const PlayerSkinBindVertex key{ index, { vertex.n[0], vertex.n[1], vertex.n[2] } };
            const auto [slot, inserted] = poseSlots.try_emplace(key, source->bindVertices.size());
            if (inserted)
                source->bindVertices.push_back(key);
            slots.push_back(slot->second);
        }

        const auto dl = std::dynamic_pointer_cast<Fast::DisplayList>(PlayerFlexSkin_Load(meshPath));
        const unsigned index = source->buffers.size();
        if (!dl || !meshIds.emplace(CRC64(meshPath.c_str()), index).second)
            return nullptr;
        const auto materialHash = PlayerSkinSourceMaterial(meshPath, root);
        auto parsed = PlayerSkinReadSourceList(*dl, false, meshIds, CRC64(vertexPath.c_str()), binding.count,
                                               materialHash, index, entry.gerudoPoc14);
        if (!parsed)
            return nullptr;
        source->buffers.push_back({ { original, original + binding.count }, std::move(*parsed) });
    }

    std::vector<bool> usedBuffers(meshIds.size());
    for (size_t i = 0; i < limbCount; ++i) {
        if (!entry.limbs[i])
            continue;
        char suffix[40];
        std::snprintf(suffix, sizeof(suffix), "Limbs/Limb%02u", static_cast<unsigned>(i));
        auto limb = std::dynamic_pointer_cast<Fast::DisplayList>(PlayerFlexSkin_Load(folder + suffix));
        if (!limb)
            continue;
        auto parsed = PlayerSkinReadSourceList(*limb, true, meshIds, 0, 0, 0, 0);
        if (!parsed)
            return nullptr;
        for (const auto& reference : parsed->references)
            usedBuffers[reference.buffer] = true;
        source->limbs[i] = std::move(*parsed);
    }
    if (std::find(usedBuffers.begin(), usedBuffers.end(), false) != usedBuffers.end())
        return nullptr;
    for (size_t i = 0; i < count; ++i) {
        if (!source->used[i])
            continue;
        const auto& vertex = decoded->vertices[i];
        for (size_t j = vertex.first; j < vertex.end; ++j)
            source->usedBones[decoded->influences[j].bone] = true;
    }
    source->plan = std::move(*decoded);
    return source;
}

const void* PlayerSkinResolve(void** skeleton, int matrixCount, const std::string& path,
                              SOH::LimbType limbType = SOH::LimbType::LOD, bool rain = false) {
    if (!skeleton || matrixCount < 1 || matrixCount > 32) return nullptr;
    const bool exact = limbType == SOH::LimbType::Standard;
    auto rig = std::dynamic_pointer_cast<SOH::Skeleton>(PlayerFlexSkin_Load(path, exact));
    if (!rig || rig->type != SOH::SkeletonType::Flex || rig->limbType != limbType ||
        rig->skeletonData.flexSkeletonHeader.sh.segment != skeleton ||
        rig->skeletonData.flexSkeletonHeader.dListCount != matrixCount || rig->limbCount < 1 || rig->limbCount > 32)
        return nullptr;
    const std::string base = path + (rain ? "/Skin/Rain/" : "/Skin/");
    auto resource = std::dynamic_pointer_cast<SOH::Array>(PlayerFlexSkin_Load(base + "Palette", exact));
    if (!resource || resource->ArrayType != SOH::ArrayResourceType::Scalar ||
        resource->ArrayScalarType != SOH::ScalarType::ZSCALAR_U16 || resource->ArrayCount != resource->Scalars.size() ||
        resource->Scalars.size() < 4 ||
        resource->Scalars.size() > 4 + size_t(matrixCount) * 24 + size_t(256 - matrixCount) * 3)
        return nullptr;
    const auto cacheKey = std::make_tuple(base, reinterpret_cast<uintptr_t>(resource.get()),
                                        reinterpret_cast<uintptr_t>(rig.get()),
                                        !exact && ResourceMgr_IsAltAssetsEnabled());
    const auto cached = playerSkinCache.find(cacheKey);
    if (cached != playerSkinCache.end())
        return cached->second.plan.inverse.size() == size_t(matrixCount) ? &cached->second : nullptr;
    std::vector<uint16_t> words;
    words.reserve(resource->Scalars.size());
    for (const auto& scalar : resource->Scalars) words.push_back(scalar.u16);
    auto plan = PlayerFlexSkin::Decode(words, matrixCount);
    if (!plan) return nullptr;
    PlayerSkinEntry entry{ resource, rig, std::move(*plan), {}, {}, {}, {}, {} };
    entry.gerudoPoc14 = path.starts_with("objects/forms/gerudo/");
    bool any = false;
    for (int i = 0; i < rig->limbCount; ++i) {
        char suffix[32];
        std::snprintf(suffix, sizeof(suffix), "Limbs/Limb%02d", i);
        auto limb = std::dynamic_pointer_cast<Fast::DisplayList>(PlayerFlexSkin_Load(base + suffix, exact));
        if (limb && limb->GetPointerSize()) {
            entry.limbs[i] = std::move(limb);
            any = true;
        }
        if (rain) {
            std::snprintf(suffix, sizeof(suffix), "Rigid/Limb%02d", i);
            auto rigid = std::dynamic_pointer_cast<Fast::DisplayList>(PlayerFlexSkin_Load(base + suffix, exact));
            if (rigid && rigid->GetPointerSize())
                entry.rigid[i] = std::move(rigid);
        }
    }
    if (!any) return nullptr;
    entry.springs = PlayerSkinLoadSprings(base + "Springs", entry.plan, words, exact);
    if (!exact) {
        entry.volume = PlayerSkinLoadVolume(base + "Volume", entry.plan, words);
        entry.source = PlayerSkinLoadSource(path, entry, rig->limbCount);
    }
    return &playerSkinCache.emplace(cacheKey, std::move(entry)).first->second;
}
} // namespace

extern "C" void PlayerFlexSkin_ClearCache(void) {
    playerSprings = {};
    npcSprings.clear();
    Combo::GetPlayerSkinFrameInterpolation<Vtx>().ClearHistory();
    playerSkinCache.clear();
}

static const void* PlayerSkinFindPlan(void** skeleton, s32 matrixCount) {
    if (!skeleton || matrixCount < 1 || matrixCount > 32) return nullptr;
    // The form archive is mounted under its own exact namespace, not registered as a vanilla rig.
    if (matrixCount == 18) {
        for (const char* path : { "objects/forms/gerudo/object_link_boy/gLinkAdultSkel",
                                  "objects/forms/gerudo/object_link_child/gLinkChildSkel" }) {
            if (const void* plan = PlayerSkinResolve(skeleton, matrixCount, path))
                return plan;
        }
    }
    // A private PAK/o2r skeleton must use its own source, never a vanilla alias
    // left in SkeletonPatcher after the draw-time skeleton swap.
    if (const char* path = PakLoader_GetSkinSkeletonPath(skeleton)) {
        std::string_view source(path);
        if (source.starts_with("__OTR__")) source.remove_prefix(7);
        return PlayerSkinResolve(skeleton, matrixCount, std::string(source));
    }
    for (auto it = SOH::SkeletonPatcher::skeletons.rbegin(); it != SOH::SkeletonPatcher::skeletons.rend(); ++it) {
        if (it->skelAnime && it->skelAnime->skeleton == skeleton &&
            PlayerFlexSkin::PlayerSkeleton(it->vanillaSkeletonPath))
            return PlayerSkinResolve(skeleton, matrixCount,
                                     std::string(PlayerFlexSkin::Canonical(it->vanillaSkeletonPath)));
    }
    return nullptr;
}
extern "C" bool PlayerFlexSkin_IsGerudoPoc14(void** skeleton, s32 matrixCount) {
    const auto* entry = static_cast<const PlayerSkinEntry*>(PlayerSkinFindPlan(skeleton, matrixCount));
    return entry && entry->gerudoPoc14;
}

extern "C" s32 PlayerFlexSkin_MatrixCount(const void* opaque) {
    return opaque ? static_cast<const PlayerSkinEntry*>(opaque)->plan.blends.size() : 0;
}

extern "C" const void* NpcFlexSkin_GetPlanVariant(void** skeleton, s32 matrixCount, const char* skeletonPath,
                                                bool rain) {
    if (!skeleton || !skeletonPath || matrixCount < 1 || matrixCount > 32)
        return nullptr;
    std::string_view path(skeletonPath);
    if (path.starts_with("__OTR__"))
        path.remove_prefix(7);
    // Only the exact selected rig can supply its companions. A logical stock
    // name may refer to the regular or alternate skeleton.
    const std::string requested(path);
    if (!path.starts_with("alt/") && ResourceMgr_IsAltAssetsEnabled()) {
        if (const void* plan =
                PlayerSkinResolve(skeleton, matrixCount, "alt/" + requested, SOH::LimbType::Standard, rain))
            return plan;
    }
    return PlayerSkinResolve(skeleton, matrixCount, requested, SOH::LimbType::Standard, rain);
}

extern "C" const void* NpcFlexSkin_GetPlan(void** skeleton, s32 matrixCount, const char* skeletonPath) {
    return NpcFlexSkin_GetPlanVariant(skeleton, matrixCount, skeletonPath, false);
}

extern "C" Gfx* NpcFlexSkin_SelectRigidLimb(const void* opaque, s32 index, Gfx* selected, Gfx* original) {
    if (!opaque || !selected || selected != original || index < 1 || index > 32)
        return selected;
    const auto& rigid = static_cast<const PlayerSkinEntry*>(opaque)->rigid[index - 1];
    return rigid ? rigid->GetPointer() : selected;
}

static void PlayerSkinStepSprings(PlayerSkinSpringState& history, const PlayerSkinEntry& entry, PlayState* play,
                                  const void* actor, const MtxF* native, Vec3f* offsets) {
    const u32 frame = play->gameplayFrames;
    const s16 scene = PlayerFlexSkin_SpringScene(*play);
    if (&entry != history.entry || play != history.play || actor != history.actor || scene != history.scene ||
        frame - history.frame > 1)
        history = { &entry, play, actor, scene, frame - 1, {} };

    const auto& springs = entry.springs->springs;
    for (size_t i = 0; i < springs.size(); ++i) {
        auto& state = history.states[i];
        if (frame != history.frame) {
            auto spring = springs[i];
            // POC14 spring anchors 1/4 are the right/left thigh matrices.
            // Its accepted source profile permits up to 2.6 world units of
            // displacement at the rear hip. Running drives that into an
            // inflated silhouette. Limit only these two anchor families,
            // retaining the authored torso/hair springs and rest mesh.
            if (entry.gerudoPoc14)
                spring = PlayerSpringMotion::GerudoPoc14Constrained(spring);
            const auto& m = native[spring.anchor];
            const auto& [x, y, z] = spring.point;
            PlayerSpringMotion::Step(state, spring, {
                m.xx * x + m.xy * y + m.xz * z + m.xw,
                m.yx * x + m.yy * y + m.yz * z + m.yw,
                m.zx * x + m.zy * y + m.zz * z + m.zw,
            });
        }
        offsets[i] = state.offset;
    }
    history.frame = frame;
}

static bool NpcFlexSkin_SharesSpringMotion(const PlayerSkinEntry& previous, const PlayerSkinEntry& next) {
    const auto& before = previous.resource->Scalars;
    const auto& after = next.resource->Scalars;
    return previous.springs == next.springs &&
           std::equal(before.begin(), before.end(), after.begin(), after.end(),
                      [](const SOH::ScalarData& a, const SOH::ScalarData& b) { return a.u16 == b.u16; });
}

extern "C" bool NpcFlexSkin_PrepareSprings(const void* opaque, PlayState* play, const Actor* actor,
                                           const MtxF* native, Vec3f* offsets) {
    if (!play || play != gPlayState || !actor)
        return false;
    if (!CVarGetInteger(PLAYER_JIGGLE_PHYSICS_CVAR, 0)) {
        npcSprings.clear();
        return false;
    }
    const auto* entry = static_cast<const PlayerSkinEntry*>(opaque);
    if (!entry || !entry->springs || !native || !offsets) {
        npcSprings.erase(actor);
        return false;
    }

    const u32 frame = play->gameplayFrames;
    const s16 scene = PlayerFlexSkin_SpringScene(*play);
    std::erase_if(npcSprings, [play, frame, scene](const auto& item) {
        const auto& history = item.second;
        return history.play != play || history.scene != scene || frame - history.frame > 1;
    });
    auto& history = npcSprings[actor];
    // Blink variants use separate draw entries. A matching palette and profile
    // attach to the same native matrices and can continue the current motion.
    if (history.entry && history.entry != entry && NpcFlexSkin_SharesSpringMotion(*history.entry, *entry)) {
        history.entry = entry;
    }
    PlayerSkinStepSprings(history, *entry, play, actor, native, offsets);
    return true;
}

extern "C" bool PlayerFlexSkin_PrepareSprings(const void* opaque, PlayState* play, const void* actor,
                                              const Vec3s* joints, const MtxF* native, Vec3f* offsets) {
    const auto* entry = static_cast<const PlayerSkinEntry*>(opaque);
    if (!play || play != gPlayState || !actor || actor != GET_PLAYER(play) || !joints ||
        (joints != GET_PLAYER(play)->skelAnime.jointTable && !(entry && entry->gerudoPoc14)))
        return false;
    if (!entry || !entry->springs || !native || !CVarGetInteger(PLAYER_JIGGLE_PHYSICS_CVAR, 0) ||
        !PlayerFlexSkin_SpringHostEligible(*GET_PLAYER(play))) {
        if (playerSprings.entry)
            playerSprings = {};
        return false;
    }

    PlayerSkinStepSprings(playerSprings, *entry, play, actor, native, offsets);
    return true;
}

extern "C" void PlayerFlexSkin_BlendMatrix(const void* opaque, s32 index, const MtxF* native, MtxF* result,
                                           const Vec3f* offsets) {
    static_assert(sizeof(MtxF) == 16 * sizeof(float));
    *result = {};
    result->xx = result->yy = result->zz = result->ww = 1.f;
    if (!opaque || !native || index < 0 || index >= PlayerFlexSkin_MatrixCount(opaque)) return;
    const auto& entry = *static_cast<const PlayerSkinEntry*>(opaque);
    const auto& plan = entry.plan;
    std::array<PlayerFlexSkin::Matrix, 32> matrices{};
    for (size_t i = 0; i < plan.inverse.size(); ++i)
        std::memcpy(matrices[i].data(), &native[i].xx, sizeof(MtxF));
    auto blended = PlayerFlexSkin::Blend(plan, index, matrices.data());
    if (!entry.volume.empty()) {
        const auto& correction = entry.volume[index];
        if (correction.strength > 0.f) {
            const auto& basis = matrices[plan.blends[index].b];
            const float scale2 = PlayerSkinVolume_Dot(basis.data(), basis.data());
            const float tolerance = scale2 * .025f;
            if (std::abs(PlayerSkinVolume_Dot(&basis[4], &basis[4]) - scale2) < tolerance &&
                std::abs(PlayerSkinVolume_Dot(&basis[8], &basis[8]) - scale2) < tolerance &&
                std::abs(PlayerSkinVolume_Dot(basis.data(), &basis[4])) < tolerance &&
                std::abs(PlayerSkinVolume_Dot(basis.data(), &basis[8])) < tolerance &&
                std::abs(PlayerSkinVolume_Dot(&basis[4], &basis[8])) < tolerance) {
                PlayerSkinVolume_Correct(blended.data(), std::sqrt(scale2), correction.pivot.data(), correction.strength);
            }
        }
    }
    std::memcpy(&result->xx, blended.data(), sizeof(MtxF));
    if (offsets && entry.springs) {
        const auto& binding = entry.springs->bindings[index];
        const Vec3f& offset = offsets[binding.spring];
        result->xw += offset.x * binding.weight;
        result->yw += offset.y * binding.weight;
        result->zw += offset.z * binding.weight;
    }
}
extern "C" u32 PlayerFlexSkin_SourceSkinVersion(void) {
    return 1;
}

extern "C" Gfx* PlayerFlexSkin_SourceLimb(const void* opaque, void* draw, Gfx* weighted) {
    if (!opaque || !draw || !weighted)
        return nullptr;
    const auto& entry = *static_cast<const PlayerSkinEntry*>(opaque);
    auto& frame = *static_cast<PlayerSkinSourceFrame*>(draw);
    for (size_t i = 0; i < entry.limbs.size(); ++i) {
        const auto& old = entry.limbs[i];
        auto& next = frame.limbs[i];
        if (old && !next.empty() && old->GetPointer() == weighted)
            return next.data();
    }
    return nullptr;
}

extern "C" void* PlayerFlexSkin_PrepareSource(const void* opaque, PlayState* play, const void* actor,
                                              const Vec3s* joints, const MtxF* native, const Vec3f* offsets) {
    if (!opaque || !play || play != gPlayState || !actor || actor != GET_PLAYER(play) || !joints || !native)
        return nullptr;
    const auto& entry = *static_cast<const PlayerSkinEntry*>(opaque);
    if (joints != GET_PLAYER(play)->skelAnime.jointTable && !entry.gerudoPoc14)
        return nullptr;
    if (!entry.source)
        return nullptr;

    static_assert(sizeof(MtxF) == sizeof(PlayerSkinSource::Matrix));
    auto& source = *entry.source;
    PlayerSkinSource::Matrix matrix;
    std::memcpy(matrix.data(), &native[0].xx, sizeof(matrix));
    const auto waistInverse = PlayerSkinSource::WaistInverse(matrix);
    if (!waistInverse)
        return nullptr;

    std::array<PlayerSkinSource::Dual, PlayerSkinSource::MaxBones> transforms;
    for (size_t bone = 0; bone < entry.plan.inverse.size(); ++bone) {
        if (!source.usedBones[bone])
            continue;
        std::memcpy(matrix.data(), &native[bone].xx, sizeof(matrix));
        const auto local = PlayerSkinSource::Compose(*waistInverse, matrix);
        const auto skin = PlayerSkinSource::Compose(local, entry.plan.inverse[bone]);
        if (!PlayerSkinSource::Uniform(skin, 1.f))
            return nullptr;
        transforms[bone] = PlayerSkinSource::Transform(skin);
    }

    std::array<PlayerSkinSource::Vec, PLAYER_SKIN_MAX_SPRINGS> localOffsets{};
    if (offsets && entry.springs && !source.springs.empty()) {
        for (size_t i = 0; i < entry.springs->springs.size(); ++i)
            localOffsets[i] = PlayerSkinSource::VectorTransform(*waistInverse, { offsets[i].x, offsets[i].y, offsets[i].z });
    }
    for (size_t i = 0; i < source.plan.vertices.size(); ++i) {
        if (!source.used[i])
            continue;
        const auto& vertex = source.plan.vertices[i];
        const auto blend = PlayerSkinSource::Blend(transforms, source.plan.influences, vertex);
        auto position = PlayerSkinSource::Position(blend, vertex.point);
        if (offsets && !source.springs.empty()) {
            const auto [index, amount] = source.springs[i];
            for (size_t axis = 0; axis < position.size(); ++axis)
                position[axis] += localOffsets[index][axis] * (amount * .01f);
        }
        for (size_t axis = 0; axis < position.size(); ++axis) {
            const float coordinate = position[axis];
            if (!PlayerFlexSkin::Finite(coordinate) || coordinate < -32768.f || coordinate > 32767.f)
                return nullptr;
            source.roundedPositions[i][axis] = static_cast<s16>(std::lround(coordinate));
        }
        source.directions[i] = blend.real;
    }

    const auto* graphics = play->state.gfxCtx;
    if (!graphics)
        return nullptr;
    const u32 generation = graphics->gfxPoolIdx;
    auto& pool = playerSkinSourcePools[generation & 1];
    if (pool.graphics != graphics || pool.generation != generation) {
        pool.graphics = graphics;
        pool.generation = generation;
        pool.used = 0;
    }
    if (pool.used == PlayerSkinSourceMaxDraws)
        return nullptr;
    if (pool.used == pool.draws.size())
        pool.draws.push_back(std::make_unique<PlayerSkinSourceFrame>());
    auto& frame = *pool.draws[pool.used++];
    frame.pose.resize(source.bindVertices.size());
    for (size_t slot = 0; slot < source.bindVertices.size(); ++slot) {
        const auto& [index, bindNormal] = source.bindVertices[slot];
        const auto normal = PlayerSkinSource::Rotate(source.directions[index],
            { static_cast<float>(bindNormal[0]), static_cast<float>(bindNormal[1]), static_cast<float>(bindNormal[2]) });
        const float length = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        const float scale = length > 0.f ? 127.f / length : 0.f;
        auto& pose = frame.pose[slot].n;
        for (size_t axis = 0; axis < normal.size(); ++axis) {
            pose.ob[axis] = source.roundedPositions[index][axis];
            pose.n[axis] = std::lround(normal[axis] * scale);
        }
    }
    frame.vertices.resize(source.buffers.size());
    frame.meshes.resize(source.buffers.size());
    for (size_t mesh = 0; mesh < source.buffers.size(); ++mesh) {
        const auto& buffer = source.buffers[mesh];
        const auto& slots = source.vertexSlots[mesh];
        auto& vertices = frame.vertices[mesh];
        vertices = buffer.original;
        for (size_t vertex = 0; vertex < vertices.size(); ++vertex) {
            Combo::CopyPlayerSkinPose(frame.pose[slots[vertex]], vertices[vertex]);
        }
        auto& commands = frame.meshes[mesh];
        commands = buffer.commands.instructions;
        for (const auto [instruction, index, offset] : buffer.commands.references)
            commands[instruction].words.w1 = reinterpret_cast<uintptr_t>(frame.vertices[index].data() + offset);
    }
    for (size_t i = 0; i < source.limbs.size(); ++i) {
        const auto& limb = source.limbs[i];
        auto& commands = frame.limbs[i];
        commands = limb.instructions;
        for (const auto [instruction, index, offset] : limb.references)
            commands[instruction].words.w1 = reinterpret_cast<uintptr_t>(frame.meshes[index].data());
    }
    const Vec3f& origin = GET_PLAYER(play)->actor.world.pos;
    Combo::GetPlayerSkinFrameInterpolation<Vtx>().Record(
        { play, actor, entry.source.get(), graphics, play->gameplayFrames, generation,
          PlayerFlexSkin_SpringScene(*play), play->roomCtx.curRoom.num, { origin.x, origin.y, origin.z } },
        frame.vertices, frame.pose, source.vertexSlots);
    return &frame;
}

extern "C" bool PlayerFlexSkin_HasSourceWrist(const void* opaque, s32 limbIndex) {
    if (!opaque || (limbIndex != 16 && limbIndex != 19))
        return false;
    const auto& source = static_cast<const PlayerSkinEntry*>(opaque)->source;
    // Neighboring native forearm and hand slots must share the source path.
    return source && !source->limbs[limbIndex - 2].instructions.empty() &&
           !source->limbs[limbIndex - 1].instructions.empty();
}

extern "C" Gfx* PlayerFlexSkin_SelectLimb(const void* opaque, s32 index, Gfx* selected, Gfx* original) {
    if (!opaque || !selected || selected != original || index < 1 || index > 32) return selected;
    const auto& limb = static_cast<const PlayerSkinEntry*>(opaque)->limbs[index - 1];
    return limb ? limb->GetPointer() : selected;
}
