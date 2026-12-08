#pragma once

#include "../gameplay/VertexPoseInterpolation.hpp"
#include "fast/VertexInterpolation.h"

#include <array>
#include <cstdint>
#include <utility>
#include <vector>

namespace Combo {

template <typename Vertex> void CopyPlayerSkinPose(const Vertex& pose, Vertex& vertex) {
    for (size_t axis = 0; axis < 3; ++axis) {
        vertex.n.ob[axis] = pose.n.ob[axis];
        vertex.n.n[axis] = pose.n.n[axis];
    }
}

struct PlayerSkinFrameKey {
    const void* play;
    const void* player;
    const void* geometry;
    const void* graphics;
    uint32_t tick;
    uint32_t generation;
    int scene;
    int room;
    std::array<float, 3> origin;
};

template <typename Vertex> class PlayerSkinFrameInterpolation {
  public:
    using Pose = std::vector<Vertex>;
    using Buffers = std::vector<Pose>;
    using VertexSlots = std::vector<std::vector<unsigned>>;

    void StartFrame(bool enabled) {
        std::swap(mPrevious, mCurrent);
        mCurrent.clear();
        mEnabled = enabled;
    }

    void ClearHistory() {
        mPrevious.clear();
        mCurrent.clear();
    }

    void Record(const PlayerSkinFrameKey& key, const Buffers& buffers, const Pose& pose, const VertexSlots& slots) {
        if (mEnabled && !buffers.empty()) {
            mCurrent.push_back({ key, &buffers, &pose, &slots });
        }
    }

    void AppendRanges(float step, std::vector<Fast::VertexInterpolationRange>& ranges) {
        if (!(step >= 0.f && step < 1.f) || !mEnabled || mPrevious.size() != mCurrent.size()) {
            return;
        }
        size_t output = 0;
        for (size_t draw = 0; draw < mCurrent.size(); ++draw) {
            const auto& old = mPrevious[draw];
            const auto& now = mCurrent[draw];
            if (!IsConsecutive(old.key, now.key) || old.slots != now.slots || old.pose->size() != now.pose->size() ||
                old.buffers->size() != now.buffers->size()) {
                continue;
            }
            const auto& previousPose = *old.pose;
            mInterpolatedPose = *now.pose;
            for (size_t vertex = 0; vertex < mInterpolatedPose.size(); ++vertex) {
                BlendRenderVertex(previousPose[vertex], mInterpolatedPose[vertex], step, true);
            }
            for (size_t buffer = 0; buffer < now.buffers->size(); ++buffer) {
                const auto& previous = old.buffers->at(buffer);
                const auto& current = now.buffers->at(buffer);
                const auto& slots = now.slots->at(buffer);
                if (previous.size() != current.size() || current.empty()) {
                    continue;
                }
                if (output == mInterpolated.size()) {
                    mInterpolated.emplace_back();
                }
                auto& result = mInterpolated[output++];
                result = current;
                for (size_t vertex = 0; vertex < current.size(); ++vertex) {
                    CopyPlayerSkinPose(mInterpolatedPose[slots[vertex]], result[vertex]);
                }
                ranges.push_back({ current.data(), result.data(), result.size() * sizeof(Vertex) });
            }
        }
    }

  private:
    struct Snapshot {
        PlayerSkinFrameKey key;
        // Native display lists and their source buffers share two graphics-pool
        // generations. Never pair skipped generations or different draw owners.
        const Buffers* buffers;
        const Pose* pose;
        const VertexSlots* slots;
    };

    static bool IsConsecutive(const PlayerSkinFrameKey& a, const PlayerSkinFrameKey& b) {
        if (a.play != b.play || a.player != b.player || a.geometry != b.geometry || a.graphics != b.graphics ||
            a.tick + 1 != b.tick || a.generation + 1 != b.generation || a.scene != b.scene || a.room != b.room) {
            return false;
        }
        float distanceSquared = 0.f;
        for (size_t axis = 0; axis < a.origin.size(); ++axis) {
            const float distance = a.origin[axis] - b.origin[axis];
            distanceSquared += distance * distance;
        }
        return distanceSquared < 100.f * 100.f;
    }

    bool mEnabled = false;
    std::vector<Snapshot> mPrevious;
    std::vector<Snapshot> mCurrent;
    Pose mInterpolatedPose;
    Buffers mInterpolated;
};

template <typename Vertex>
#if defined(__GNUC__) && !defined(_WIN32)
__attribute__((visibility("hidden")))
#endif
inline PlayerSkinFrameInterpolation<Vertex>&
GetPlayerSkinFrameInterpolation() {
    // OoT and MM have separate render histories even in the combined process.
    static PlayerSkinFrameInterpolation<Vertex> interpolation;
    return interpolation;
}

} // namespace Combo
