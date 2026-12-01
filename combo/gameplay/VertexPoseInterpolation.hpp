#pragma once

#include <cmath>
#include <cstddef>

namespace Combo {

template <typename Vertex> void BlendRenderVertex(const Vertex& previous, Vertex& current, float step, bool lit) {
    for (size_t axis = 0; axis < 3; ++axis) {
        current.v.ob[axis] = std::round(std::lerp(static_cast<double>(previous.v.ob[axis]),
                                                  static_cast<double>(current.v.ob[axis]), static_cast<double>(step)));
    }
    if (lit) {
        float normal[3];
        for (size_t axis = 0; axis < 3; ++axis) {
            normal[axis] =
                std::lerp(static_cast<float>(previous.n.n[axis]), static_cast<float>(current.n.n[axis]), step);
        }
        const float length = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        if (length > 1.0f) {
            for (size_t axis = 0; axis < 3; ++axis) {
                current.n.n[axis] = std::lround(normal[axis] * 127.0f / length);
            }
        }
    }
}

} // namespace Combo
