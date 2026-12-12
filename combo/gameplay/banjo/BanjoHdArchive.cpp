#include "BanjoHdArchive.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string_view>

#include <ship/Context.h>
#include <ship/resource/CrossRMRegistry.h>
#include <ship/resource/ResourceManager.h>

namespace {

struct ArchiveEntry {
    std::string_view name;
    bool optional = false;
};

constexpr std::array kEntries = {
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "mesh.bin" },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "idle.bin" },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "walk.bin" },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "run.bin" },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "jump.bin" },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "fall.bin" },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "swim.bin" },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "tread.bin" },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "trot.bin" },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "crouch_hands.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "crouch_rig.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "egg_forward_rig.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "egg_rear_rig.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "roll.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "carry_idle.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "carry_walk.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "carry_throw.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "carry_idle_socket.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "carry_walk_socket.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "carry_throw_socket.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "carry_lift_socket.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "flap_enter.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "flap.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "flip_enter.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "flip_hold.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "flip_exit.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "flip_land_tucked.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "door_left.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "door_right.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "present_item.bin", true },
    ArchiveEntry{ BANJO_HD_ARCHIVE_ROOT "present_item_socket.bin", true },
};
constexpr std::array<const char*, 10> kDraws = {
    BANJO_HD_ARCHIVE_ROOT "body",         BANJO_HD_ARCHIVE_ROOT "legs",         BANJO_HD_ARCHIVE_ROOT "banjo_eye0",
    BANJO_HD_ARCHIVE_ROOT "banjo_eye1",   BANJO_HD_ARCHIVE_ROOT "banjo_eye2",   BANJO_HD_ARCHIVE_ROOT "banjo_eye3",
    BANJO_HD_ARCHIVE_ROOT "kazooie_eye0", BANJO_HD_ARCHIVE_ROOT "kazooie_eye1", BANJO_HD_ARCHIVE_ROOT "kazooie_eye2",
    BANJO_HD_ARCHIVE_ROOT "kazooie_eye3",
};
constexpr size_t kHeaderSize = 8;
constexpr size_t kMaxMeshSize = kHeaderSize + BANJO_HD_MAX_VERTICES * 4u;
constexpr size_t kMaxClipSize = kHeaderSize + BANJO_HD_MAX_VERTICES * BANJO_HD_MAX_SAMPLES * 10u;

struct PackCache {
    std::weak_ptr<Ship::ArchiveManager> manager;
    std::weak_ptr<Ship::Archive> pack;
    uint64_t revision = 0;
    uint64_t generation = 0;
    std::array<std::shared_ptr<const std::vector<char>>, kEntries.size()> bytes{};
    std::array<bool, kEntries.size()> attempted{};
};

PackCache sCache;

std::shared_ptr<Ship::ArchiveManager> ActiveArchives(std::string_view owner) {
    if (owner != "oot" && owner != "mm") {
        return {};
    }
    const auto context = Ship::Context::GetRawInstance();
    const auto active = context ? context->GetResourceManager() : nullptr;
    if (!active) {
        return {};
    }
#ifdef COMBO_BUILD
    if (Ship::CrossRMRegistry::Get(std::string(owner)) != active) {
        return {};
    }
#elif defined(SOH_BUILD_DLL)
    if (owner != "oot") {
        return {};
    }
#elif defined(MM_BUILD_DLL)
    if (owner != "mm") {
        return {};
    }
#endif
    return active->GetArchiveManager();
}

bool PackOwnsDraws(Ship::ArchiveManager& archives, const std::shared_ptr<Ship::Archive>& pack) {
    return std::all_of(kDraws.begin(), kDraws.end(), [&](const char* path) {
        if (!archives.HasFile(path) || archives.GetArchiveFromFile(path) != pack) {
            return false;
        }
        const auto alt = std::string("alt/") + path;
        return !archives.HasFile(alt) || archives.GetArchiveFromFile(alt) == pack;
    });
}

std::shared_ptr<Ship::Archive> ReadyPack(const char* owner) {
    const auto archives = owner ? ActiveArchives(owner) : nullptr;
    if (!archives) {
        return {};
    }
    const auto revision = archives->GetMountRevision();
    if (sCache.manager.lock() != archives || sCache.revision != revision) {
        sCache.manager = archives;
        sCache.revision = revision;
        ++sCache.generation;
        sCache.bytes.fill(nullptr);
        sCache.attempted.fill(false);
        sCache.pack.reset();

        const std::string mesh(kEntries.front().name);
        const auto pack = archives->HasFile(mesh) ? archives->GetArchiveFromFile(mesh) : nullptr;
        if (pack && pack->IsLoaded() && PackOwnsDraws(*archives, pack) &&
            std::all_of(kEntries.begin(), kEntries.end(), [&](const ArchiveEntry& entry) {
                return entry.optional || pack->HasFile(std::string(entry.name));
            })) {
            sCache.pack = pack;
        }
    }
    return sCache.pack.lock();
}

} // namespace

extern "C" uint64_t BanjoHdArchive_Generation(const char* owner) {
    try {
        return ReadyPack(owner) ? sCache.generation : 0;
    } catch (...) { return 0; }
}

extern "C" const uint8_t* BanjoHdArchive_Load(const char* owner, const char* entry, size_t* size) {
    if (!size) {
        return nullptr;
    }
    *size = 0;
    if (!entry) {
        return nullptr;
    }
    const auto match = std::find_if(kEntries.begin(), kEntries.end(),
                                    [&](const ArchiveEntry& candidate) { return candidate.name == entry; });
    if (match == kEntries.end()) {
        return nullptr;
    }
    try {
        const auto pack = ReadyPack(owner);
        if (!pack) {
            return nullptr;
        }
        const size_t index = match - kEntries.begin();
        auto& bytes = sCache.bytes[index];
        if (!sCache.attempted[index]) {
            sCache.attempted[index] = true;
            // Optional action clips can be mounted beside the player archive.
            const auto archives = sCache.manager.lock();
            auto source = pack;
            if (match->optional) {
                source = archives && archives->HasFile(entry) ? archives->GetArchiveFromFile(entry) : nullptr;
            }
            const auto file = source ? source->LoadFile(entry) : nullptr;
            const size_t limit = index == 0 ? kMaxMeshSize : kMaxClipSize;
            if (file && file->Buffer && file->Buffer->size() >= kHeaderSize && file->Buffer->size() <= limit) {
                bytes = file->Buffer;
            }
        }
        if (bytes) {
            *size = bytes->size();
            return reinterpret_cast<const uint8_t*>(bytes->data());
        }
    } catch (...) { return nullptr; }
    return nullptr;
}
