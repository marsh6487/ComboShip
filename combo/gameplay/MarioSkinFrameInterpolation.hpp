#pragma once

#include "CrossoverMeshInterpolation.hpp"
#include "MarioSkinAnimation.h"
#include "MarioSkinFrameInterpolation.h"

#include <cstring>
#include <numbers>
#include <unordered_map>

namespace Combo {

class MarioSkinFrameInterpolation {
  public:
    void StartFrame() {
        mCurrentFrame ^= 1;
        mFrames[mCurrentFrame].destination = nullptr;
    }

    void Record(const CrossoverMeshPose& pose, Mtx* destination, float matrices[][4][4], float headingX, float headingZ,
                unsigned heldCap) {
        auto& current = mFrames[mCurrentFrame];
        if (current.destination) {
            return;
        }
        current.pose = pose;
        current.destination = destination;
        current.heading = std::atan2(headingX, headingZ);
        current.heldCap = heldCap;
        std::memcpy(current.matrices.data(), matrices, (MARIO_SKIN_JOINT_COUNT + (heldCap != 0)) * sizeof(MtxF));
    }

    void AppendMatrices(float step, std::unordered_map<Mtx*, MtxF>& replacements) const {
        const auto& currentFrame = mFrames[mCurrentFrame];
        const auto& previousFrame = mFrames[mCurrentFrame ^ 1];
        if (step >= 1.f || !previousFrame.destination || !currentFrame.destination ||
            !AreCrossoverPosesConsecutive(previousFrame.pose, currentFrame.pose)) {
            return;
        }
        // Align the two samples to an interpolated heading before blending the joints.
        // A direct average between opposed facings would flatten the model during a turn.
        const float turn =
            std::remainder(currentFrame.heading - previousFrame.heading, 2.f * std::numbers::pi_v<float>);
        const float oldSine = std::sin(step * turn);
        const float oldCosine = std::cos(step * turn);
        const float newSine = std::sin((step - 1.f) * turn);
        const float newCosine = std::cos((step - 1.f) * turn);
        const bool blendCap = currentFrame.heldCap != 0 && currentFrame.heldCap == previousFrame.heldCap;
        for (size_t joint = 0; joint < MARIO_SKIN_JOINT_COUNT + blendCap; ++joint) {
            MtxF previous = previousFrame.matrices[joint];
            MtxF current = currentFrame.matrices[joint];
            TurnAroundOrigin(previous, previousFrame.pose.origin, oldSine, oldCosine);
            TurnAroundOrigin(current, currentFrame.pose.origin, newSine, newCosine);
            for (size_t axis = 0; axis < 4; ++axis) {
                for (size_t coord = 0; coord < 3; ++coord) {
                    current.mf[axis][coord] = std::lerp(previous.mf[axis][coord], current.mf[axis][coord], step);
                }
            }
            // The rotation around the actor can briefly move a joint outside s16.16 range.
            if (std::all_of(current.mf[3], current.mf[3] + 3, [](float x) { return x >= -32768.f && x < 32768.f; })) {
                replacements.insert_or_assign(currentFrame.destination + joint, current);
            }
        }
    }

  private:
    static void TurnAroundOrigin(MtxF& matrix, const float origin[3], float sine, float cosine) {
        matrix.mf[3][0] -= origin[0];
        matrix.mf[3][2] -= origin[2];
        for (auto& axis : matrix.mf) {
            const float x = axis[0];
            const float z = axis[2];
            axis[0] = cosine * x + sine * z;
            axis[2] = cosine * z - sine * x;
        }
        matrix.mf[3][0] += origin[0];
        matrix.mf[3][2] += origin[2];
    }

    struct Snapshot {
        CrossoverMeshPose pose{};
        Mtx* destination = nullptr;
        float heading = 0.f;
        unsigned heldCap = 0;
        std::array<MtxF, MARIO_SKIN_JOINT_COUNT + 1> matrices{};
    };

    Snapshot mFrames[2];
    unsigned mCurrentFrame = 0;
};

} // namespace Combo
