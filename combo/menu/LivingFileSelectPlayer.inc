// Included once, after PlayerFlexSkinBridge and seasonal bridges in each host.
// Uses the same checked resource resolver and authored source skin as gameplay;
// this path owns its pose and display-list buffers, with no PlayState, Actor,
// skeleton patcher registration, save mutation, or gameplay interpolation history.
#include "LivingFileSelectPlayer.h"

namespace {
constexpr size_t kPreviewWords = 67;
constexpr size_t kPreviewJoints = 22;
constexpr size_t kPreviewLimbs = 21;
constexpr size_t kPreviewDrawSlots = 18;

struct PreviewBone {
    MtxF matrix;
    Gfx* draw = nullptr;
    int limb = -1;
};

bool PreviewMatrixFits(const MtxF& matrix) {
    for (size_t i = 0; i < 16; ++i) {
        const auto value = (&matrix.xx)[i];
        if (!PlayerFlexSkin::Finite(value) || value < -32768.f || value > 32767.f)
            return false;
    }
    return true;
}

bool PreviewCollect(const SOH::Skeleton& rig, const std::array<Vec3s, kPreviewJoints>& joints,
                    int index, std::array<bool, kPreviewLimbs>& seen,
                    std::array<PreviewBone, kPreviewDrawSlots>& bones, size_t& count) {
    if (index < 0 || index >= static_cast<int>(seen.size()) || seen[index])
        return false;
    seen[index] = true;
    auto* limb = static_cast<LodLimb*>(rig.skeletonData.flexSkeletonHeader.sh.segment[index]);
    if (!limb)
        return false;
    const Vec3s& translation = index == 0 ? joints[0] : limb->jointPos;
    Vec3f pos{ static_cast<float>(translation.x), static_cast<float>(translation.y),
               static_cast<float>(translation.z) };
    Vec3s rotation = joints[index + 1];
    Matrix_Push();
    Matrix_TranslateRotateZYX(&pos, &rotation);
    if (limb->dLists[0]) {
        if (count == bones.size()) {
            Matrix_Pop();
            return false;
        }
        Matrix_Get(&bones[count].matrix);
        bones[count].draw = limb->dLists[0];
        bones[count++].limb = index;
    }
    bool valid = limb->child == LIMB_DONE || PreviewCollect(rig, joints, limb->child, seen, bones, count);
    Matrix_Pop();
    return valid && (limb->sibling == LIMB_DONE || PreviewCollect(rig, joints, limb->sibling, seen, bones, count));
}

bool PreviewReadPose(const std::string& root, uint16_t frame,
                     std::array<Vec3s, kPreviewJoints>& joints, u16& face) {
    const auto clip = std::dynamic_pointer_cast<SOH::PlayerAnimation>(PlayerFlexSkin_Load(root + "/Animations/FreeIdle3DS"));
    const auto delta = std::dynamic_pointer_cast<SOH::PlayerAnimation>(PlayerFlexSkin_Load(root + "/Animations/FreeIdleArms"));
    const auto anchor = std::dynamic_pointer_cast<SOH::Array>(PlayerFlexSkin_Load(root + "/Animations/RootAnchor"));
    constexpr size_t bytes = LIVING_FILE_SELECT_IDLE_FRAMES * kPreviewWords * sizeof(int16_t);
    if (!clip || clip->GetPointerSize() != bytes || (delta && delta->GetPointerSize() != bytes) ||
        !anchor || anchor->ArrayType != SOH::ArrayResourceType::Scalar ||
        anchor->ArrayScalarType != SOH::ScalarType::ZSCALAR_U16 || anchor->Scalars.size() != 5 ||
        anchor->ArrayCount != anchor->Scalars.size() ||
        anchor->Scalars[0].u16 != 0x5253 || anchor->Scalars[1].u16 != 1)
        return false;
    const auto* words = clip->GetPointer() + (frame % LIVING_FILE_SELECT_IDLE_FRAMES) * kPreviewWords;
    const auto* overlay = delta ? delta->GetPointer() + (frame % LIVING_FILE_SELECT_IDLE_FRAMES) * kPreviewWords : nullptr;
    for (size_t j = 0; j < joints.size(); ++j) {
        const size_t word = j * 3;
        joints[j] = { words[word], words[word + 1], words[word + 2] };
        if (overlay && j >= SEASONAL_IDLE_FIRST_ARM && j < SEASONAL_IDLE_FIRST_ARM + SEASONAL_IDLE_ARM_COUNT) {
            joints[j].x = static_cast<s16>(static_cast<u16>(joints[j].x) + static_cast<u16>(overlay[word]));
            joints[j].y = static_cast<s16>(static_cast<u16>(joints[j].y) + static_cast<u16>(overlay[word + 1]));
            joints[j].z = static_cast<s16>(static_cast<u16>(joints[j].z) + static_cast<u16>(overlay[word + 2]));
        }
    }
    // The archive's idle is authored with the vanilla free-wait translation.
    // Rebase to the seasonal root anchor exactly as the gameplay draw bridge does.
    constexpr int16_t base[] = { -57, 3377, 0 };
    const int x = static_cast<int16_t>(anchor->Scalars[2].u16) + words[0] - base[0];
    const int y = static_cast<int16_t>(anchor->Scalars[3].u16) + words[1] - base[1];
    const int z = static_cast<int16_t>(anchor->Scalars[4].u16) + words[2] - base[2];
    if (x < INT16_MIN || x > INT16_MAX || y < INT16_MIN || y > INT16_MAX || z < INT16_MIN || z > INT16_MAX)
        return false;
    joints[0] = { static_cast<s16>(x), static_cast<s16>(y), static_cast<s16>(z) };
    face = static_cast<u16>(words[66]);
    return true;
}
} // namespace

namespace {
struct PreviewDrawStorage {
    PlayerSkinSourceFrame skin;
    std::shared_ptr<SOH::Skeleton> rig;
    std::array<std::shared_ptr<Fast::DisplayList>, 2> hands;
    std::array<std::string, 2> face;
};
struct PreviewPool {
    const GraphicsContext* graphics = nullptr;
    u32 generation = 0;
    size_t used = 0;
    std::vector<std::unique_ptr<PreviewDrawStorage>> draws;
};
std::array<PreviewPool, 2> sPreviewPools;

PreviewDrawStorage* PreviewStorage(GraphicsContext* graphics) {
    const u32 generation = graphics->gfxPoolIdx;
    auto& pool = sPreviewPools[generation & 1];
    if (pool.graphics != graphics || pool.generation != generation) {
        pool.graphics = graphics;
        pool.generation = generation;
        pool.used = 0;
    }
    // Independent allocations remain stable until the renderer retires this
    // graphics-pool generation, including multiple previews in one frame.
    if (pool.used >= 3)
        return nullptr;
    if (pool.used == pool.draws.size())
        pool.draws.push_back(std::make_unique<PreviewDrawStorage>());
    return pool.draws[pool.used++].get();
}

bool PreviewDeform(const PlayerSkinEntry& entry, const MtxF* native, PlayerSkinSourceFrame& frame) {
    if (!entry.source)
        return false;
    const auto& source = *entry.source;
    static_assert(sizeof(MtxF) == sizeof(PlayerSkinSource::Matrix));
    PlayerSkinSource::Matrix matrix;
    std::memcpy(matrix.data(), &native[0].xx, sizeof(matrix));
    const auto waistInverse = PlayerSkinSource::WaistInverse(matrix);
    if (!waistInverse)
        return false;
    std::array<PlayerSkinSource::Dual, PlayerSkinSource::MaxBones> transforms{};
    for (size_t bone = 0; bone < entry.plan.inverse.size(); ++bone) {
        if (!source.usedBones[bone])
            continue;
        std::memcpy(matrix.data(), &native[bone].xx, sizeof(matrix));
        const auto local = PlayerSkinSource::Compose(*waistInverse, matrix);
        const auto skin = PlayerSkinSource::Compose(local, entry.plan.inverse[bone]);
        if (!PlayerSkinSource::Uniform(skin, 1.f))
            return false;
        transforms[bone] = PlayerSkinSource::Transform(skin);
    }

    // Use the gameplay source-skin decoder and DQ transform, but never write
    // its actor interpolation history, spring simulation or shared scratch.
    // Menu pose is deterministic from the selected animation frame.
    frame.pose.resize(source.bindVertices.size());
    std::vector<std::array<s16, 3>> positions(source.plan.vertices.size());
    std::vector<decltype(source.directions)::value_type> directions(source.plan.vertices.size());
    for (size_t i = 0; i < source.plan.vertices.size(); ++i) {
        if (!source.used[i])
            continue;
        const auto& vertex = source.plan.vertices[i];
        const auto blend = PlayerSkinSource::Blend(transforms, source.plan.influences, vertex);
        const auto position = PlayerSkinSource::Position(blend, vertex.point);
        for (size_t axis = 0; axis < position.size(); ++axis) {
            const float coordinate = position[axis];
            if (!PlayerFlexSkin::Finite(coordinate) || coordinate < -32768.f || coordinate > 32767.f)
                return false;
            positions[i][axis] = static_cast<s16>(std::lround(coordinate));
        }
        directions[i] = blend.real;
    }
    for (size_t slot = 0; slot < source.bindVertices.size(); ++slot) {
        const auto& [index, bindNormal] = source.bindVertices[slot];
        const auto normal = PlayerSkinSource::Rotate(directions[index],
            { static_cast<float>(bindNormal[0]), static_cast<float>(bindNormal[1]), static_cast<float>(bindNormal[2]) });
        const float length = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        const float scale = length > 0.f ? 127.f / length : 0.f;
        auto& pose = frame.pose[slot].n;
        for (size_t axis = 0; axis < normal.size(); ++axis) {
            pose.ob[axis] = positions[index][axis];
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
        for (size_t vertex = 0; vertex < vertices.size(); ++vertex)
            Combo::CopyPlayerSkinPose(frame.pose[slots[vertex]], vertices[vertex]);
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
    return true;
}
} // namespace

extern "C" bool LivingFileSelectPlayer_Draw(GraphicsContext* gfxCtx, int season,
                                              const LivingFileSelectPlayerState* state) {
    if (!gfxCtx || !state || season < 0 || season >= 4)
        return false;
    const std::string canonical = SeasonalOutfits::Skeleton("din", true, season);
    const std::string path = canonical.substr(7);
    const std::string root = path.substr(0, path.rfind('/'));
    auto rig = std::dynamic_pointer_cast<SOH::Skeleton>(PlayerFlexSkin_Load(path));
    // Authored private packs are not part of the global mod mount. On a
    // cold title entry, mount only the exact requested adult seasonal body
    // via the ordinary sticky PAK mount path, then retry the resource.
    if (!rig && PakLoader_MountSeasonalPreview(canonical.c_str()))
        rig = std::dynamic_pointer_cast<SOH::Skeleton>(PlayerFlexSkin_Load(path));
    if (!rig || rig->type != SOH::SkeletonType::Flex || rig->limbType != SOH::LimbType::LOD ||
        rig->limbCount != kPreviewLimbs || rig->skeletonData.flexSkeletonHeader.dListCount != kPreviewDrawSlots ||
        !rig->skeletonData.flexSkeletonHeader.sh.segment)
        return false;
    const auto* plan = static_cast<const PlayerSkinEntry*>(
        PlayerSkinResolve(rig->skeletonData.flexSkeletonHeader.sh.segment, kPreviewDrawSlots, path));
    if (!plan || !plan->source)
        return false;

    std::array<Vec3s, kPreviewJoints> joints{};
    u16 face;
    if (!PreviewReadPose(root, state->frame, joints, face))
        return false;
    std::array<PreviewBone, kPreviewDrawSlots> bones{};
    std::array<bool, kPreviewLimbs> seen{};
    size_t count = 0;
    Vec3f origin{};
    Vec3s rotation{ 0, state->yaw, 0 };
    Matrix_Push();
    Matrix_TranslateRotateZYX(&origin, &rotation);
    const bool valid = PreviewCollect(*rig, joints, 0, seen, bones, count);
    Matrix_Pop();
    if (!valid || count != kPreviewDrawSlots ||
        std::find(seen.begin(), seen.end(), false) != seen.end())
        return false;

    std::array<MtxF, kPreviewDrawSlots> native;
    for (size_t i = 0; i < count; ++i) {
        native[i] = bones[i].matrix;
        if (!PreviewMatrixFits(native[i]))
            return false;
    }

    const size_t extra = PlayerFlexSkin_MatrixCount(plan);
    if (extra > 256 - count)
        return false;
    std::vector<MtxF> blend(extra);
    for (size_t i = 0; i < extra; ++i) {
        PlayerFlexSkin_BlendMatrix(plan, i, native.data(), &blend[i], nullptr);
        if (!PreviewMatrixFits(blend[i]))
            return false;
    }
    const uintptr_t head = reinterpret_cast<uintptr_t>(gfxCtx->polyOpa.p);
    const uintptr_t tail = reinterpret_cast<uintptr_t>(gfxCtx->polyOpa.d) & ~uintptr_t(15);
    const size_t bytes = (count + extra) * sizeof(Mtx);
    if (!head || tail < head || bytes + (2 * count + 3) * sizeof(Gfx) + 1024 > tail - head)
        return false;

    auto* storage = PreviewStorage(gfxCtx);
    if (!storage || !PreviewDeform(*plan, native.data(), storage->skin))
        return false;
    storage->rig = rig;

    // Use the normal open-hand native source geometry where authored (the
    // wrist and forearm must deform together). Otherwise select the archive's
    // native open hand resource, never a closed/equipment-grip display list.
    for (int side = 0; side < 2; ++side) {
        storage->hands[side] = std::dynamic_pointer_cast<Fast::DisplayList>(PlayerFlexSkin_Load(
            root + (side == 0 ? "/gLinkAdultLeftHandNearDL" : "/gLinkAdultRightHandNearDL")));
        if (!PlayerFlexSkin_HasSourceWrist(plan, side == 0 ? 16 : 19) &&
            (!storage->hands[side] || !storage->hands[side]->GetPointerSize()))
            return false;
    }

    static constexpr const char* eyes[] = { "Open", "Half", "Closedf", "RollLeft", "RollRight", "Shock", "Unk1", "Unk2" };
    const int eye = std::clamp((face & 15) - 1, 0, 7);
    const int mouth = std::clamp((face >> 4) - 1, 0, 3);
    storage->face[0] = "__OTR__" + root + "/gLinkAdultEyes" + eyes[eye] + "Tex";
    storage->face[1] = "__OTR__" + root + "/gLinkAdultMouth" + std::to_string(mouth + 1) + "Tex";

    // Native matrices and queued DLs use the same title-screen graphics pool.
    auto* matrices = reinterpret_cast<Mtx*>(tail - bytes);
    gfxCtx->polyOpa.d = reinterpret_cast<Gfx*>(matrices);
    for (size_t i = 0; i < count; ++i)
        Matrix_MtxFToMtx(&native[i], matrices + i);
    for (size_t i = 0; i < extra; ++i)
        Matrix_MtxFToMtx(&blend[i], matrices + count + i);

    Gfx*& dl = gfxCtx->polyOpa.p;
    gSPSegment(dl++, 0x0D, reinterpret_cast<uintptr_t>(matrices));
    gSPSegment(dl++, 0x08, reinterpret_cast<uintptr_t>(storage->face[0].c_str()));
    gSPSegment(dl++, 0x09, reinterpret_cast<uintptr_t>(storage->face[1].c_str()));
    for (size_t i = 0; i < count; ++i) {
        const int limb = bones[i].limb;
        Gfx* draw = bones[i].draw;
        const int side = limb == 15 ? 0 : limb == 18 ? 1 : -1;
        if (side >= 0 && !PlayerFlexSkin_HasSourceWrist(plan, limb + 1))
            draw = storage->hands[side]->GetPointer();
        else if (!storage->skin.limbs[limb].empty())
            draw = storage->skin.limbs[limb].data();
        else
            draw = PlayerFlexSkin_SelectLimb(plan, limb + 1, draw, draw);
        gSPMatrix(dl++, matrices + i, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
        gSPDisplayList(dl++, draw);
    }
    return true;
}
