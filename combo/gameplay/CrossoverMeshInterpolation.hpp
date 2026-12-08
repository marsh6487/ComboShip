#pragma once

#include "CrossoverMeshInterpolation.h"
#include "VertexPoseInterpolation.hpp"
#include "fast/VertexInterpolation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

namespace Combo {

class CrossoverMeshInterpolation {
  public:
    void StartFrame() {
        std::swap(mPrevious, mCurrent);
        mCurrent.source = nullptr;
    }

    void Record(CrossoverMeshKind kind, const CrossoverMeshPose& pose, const Vtx* vertices, size_t count) {
        // Only the active in-world transformation publishes a mesh.
        if (mCurrent.source || count == 0) {
            return;
        }
        mCurrent.kind = kind;
        mCurrent.pose = pose;
        mCurrent.source = vertices;
        mCurrent.vertices.assign(vertices, vertices + count);
    }

    std::span<const Fast::VertexInterpolationRange> Interpolate(float step) {
        if (step >= 1.0f || !mPrevious.source || !mCurrent.source || mPrevious.kind != mCurrent.kind ||
            !IsConsecutive(mPrevious.pose, mCurrent.pose)) {
            return {};
        }

        const bool worldSpace = mCurrent.kind == CROSSOVER_MESH_MARIO;
        const bool sameLayout = HasMatchingVertices(mPrevious, mCurrent, worldSpace);
        if (!worldSpace && !sameLayout) {
            return {};
        }

        mInterpolated = mCurrent.vertices;
        if (sameLayout) {
            const bool lit = mCurrent.kind == CROSSOVER_MESH_PIKACHU || mCurrent.kind == CROSSOVER_MESH_WOLF_LINK;
            for (size_t i = 0; i < mInterpolated.size(); ++i) {
                BlendRenderVertex(mPrevious.vertices[i], mInterpolated[i], step, lit);
            }
        } else {
            // Mario's positions are in world space. A cap or mesh change
            // can still follow the interpolated player position.
            std::array<double, 3> offset;
            for (size_t axis = 0; axis < offset.size(); ++axis) {
                const float delta = mPrevious.pose.origin[axis] - mCurrent.pose.origin[axis];
                offset[axis] = std::round(delta * (1.0f - step));
            }
            for (auto& vertex : mInterpolated) {
                using Position = std::remove_reference_t<decltype(vertex.v.ob[0])>;
                for (size_t axis = 0; axis < offset.size(); ++axis) {
                    vertex.v.ob[axis] = std::clamp(vertex.v.ob[axis] + offset[axis],
                                                   static_cast<double>(std::numeric_limits<Position>::lowest()),
                                                   static_cast<double>(std::numeric_limits<Position>::max()));
                }
            }
        }
        mRange = { mCurrent.source, mInterpolated.data(), mInterpolated.size() * sizeof(Vtx) };
        return { &mRange, 1 };
    }

  private:
    struct Snapshot {
        CrossoverMeshKind kind{};
        CrossoverMeshPose pose{};
        const Vtx* source = nullptr;
        std::vector<Vtx> vertices;
    };

    static bool IsConsecutive(const CrossoverMeshPose& previous, const CrossoverMeshPose& current) {
        if (previous.player != current.player || previous.scene != current.scene || previous.room != current.room ||
            previous.tick + 1 != current.tick) {
            return false;
        }

        // Quick Attack, warps and respawns can move the player discontinuously.
        constexpr float maxTravelPerTick = 100.0f;
        float distanceSquared = 0.0f;
        for (size_t axis = 0; axis < 3; ++axis) {
            const float distance = current.origin[axis] - previous.origin[axis];
            distanceSquared += distance * distance;
        }
        return distanceSquared < maxTravelPerTick * maxTravelPerTick;
    }

    static bool HasMatchingVertices(const Snapshot& previous, const Snapshot& current, bool compareUv) {
        if (previous.pose.geometryKey != current.pose.geometryKey ||
            previous.vertices.size() != current.vertices.size()) {
            return false;
        }
        return !compareUv ||
               std::equal(previous.vertices.begin(), previous.vertices.end(), current.vertices.begin(),
                          [](const Vtx& a, const Vtx& b) { return a.v.tc[0] == b.v.tc[0] && a.v.tc[1] == b.v.tc[1]; });
    }

    Snapshot mPrevious;
    Snapshot mCurrent;
    std::vector<Vtx> mInterpolated;
    Fast::VertexInterpolationRange mRange{};
};

} // namespace Combo
