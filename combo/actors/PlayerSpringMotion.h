#pragma once

#include "PlayerFlexSkin.h"
#include "PlayerFlexSkinPolicy.h"

#include <algorithm>
#include <bit>
#include <cstdint>

namespace PlayerSpringMotion {
inline constexpr unsigned MaxSprings = PLAYER_SKIN_MAX_SPRINGS;
inline constexpr unsigned HeaderWords = 6;
inline constexpr unsigned SpringWords = 8;
inline constexpr unsigned BindingWords = 3;

struct Spring {
    uint16_t anchor;
    std::array<float, 3> point;
    float strength;
    float stiffness;
    float damping;
    float limit;

    bool operator==(const Spring&) const = default;
};

// Approved Gerudo POC14 source weights use native thigh anchors 1 and 4.
// Retain all other spring families (including breast and hair).
inline Spring GerudoPoc14Constrained(Spring spring) {
    if (spring.anchor == 1 || spring.anchor == 4) {
        spring.strength *= .35f;
        spring.limit *= .28f;
        spring.damping *= 1.25f;
    }
    return spring;
}

struct Binding {
    uint16_t spring;
    float weight;

    bool operator==(const Binding&) const = default;
};

struct Profile {
    std::vector<Spring> springs;
    std::vector<Binding> bindings;

    bool operator==(const Profile&) const = default;
};

inline uint32_t PaletteFingerprint(const std::vector<uint16_t>& words) {
    uint32_t hash = 2166136261u;
    for (uint16_t word : words) {
        hash = (hash ^ (word & 0xff)) * 16777619u;
        hash = (hash ^ (word >> 8)) * 16777619u;
    }
    return hash;
}

inline std::optional<Profile> Decode(const std::vector<uint16_t>& words, uint32_t paletteFingerprint, size_t native,
                                     size_t blends) {
    if (words.size() < HeaderWords || words[0] != 0x5350 || words[1] != 1)
        return {};
    const unsigned springs = words[2], bindings = words[3];
    if (!springs || springs > MaxSprings || !bindings || bindings > blends ||
        (words[4] | (uint32_t(words[5]) << 16)) != paletteFingerprint ||
        words.size() != HeaderWords + springs * SpringWords + bindings * BindingWords)
        return {};

    Profile profile;
    profile.bindings.resize(blends);
    for (unsigned i = 0; i < springs; ++i) {
        const auto* row = &words[HeaderWords + i * SpringWords];
        if (row[0] >= native || row[4] < 1 || row[4] > 100 || row[5] < 15 || row[5] > 50 || row[6] < 20 ||
            row[6] > 100 || row[7] < 1 || row[7] > 800)
            return {};
        const float angularFrequency = row[5] * 0.62831853f;
        profile.springs.push_back({
            row[0],
            { static_cast<float>(std::bit_cast<int16_t>(row[1])), static_cast<float>(std::bit_cast<int16_t>(row[2])),
              static_cast<float>(std::bit_cast<int16_t>(row[3])) },
            row[4] * 0.01f,
            angularFrequency * angularFrequency,
            2.f * angularFrequency * (row[6] * 0.01f),
            row[7] * 0.01f,
        });
    }
    for (unsigned i = 0; i < bindings; ++i) {
        const auto* row = &words[HeaderWords + springs * SpringWords + i * BindingWords];
        if (row[0] >= blends || row[1] >= springs || row[2] < 1 || row[2] > 100 ||
            profile.bindings[row[0]].weight != 0.f)
            return {};
        profile.bindings[row[0]] = { row[1], row[2] * 0.01f };
    }
    return profile;
}

struct State {
    Vec3f anchor{};
    Vec3f motion{};
    Vec3f offset{};
    Vec3f velocity{};
    bool initialized = false;
};

inline bool Finite(Vec3f value) {
    return PlayerFlexSkin::Finite(value.x) && PlayerFlexSkin::Finite(value.y) && PlayerFlexSkin::Finite(value.z);
}

inline void Step(State& state, const Spring& spring, Vec3f anchor) {
    if (!Finite(anchor)) {
        state = {};
        return;
    }
    const Vec3f delta = { anchor.x - state.anchor.x, anchor.y - state.anchor.y, anchor.z - state.anchor.z };
    const float distanceSq = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
    if (!state.initialized || distanceSq > 64.f * 64.f) {
        state = { anchor, {}, {}, {}, true };
        return;
    }
    state.anchor = anchor;
    const Vec3f acceleration = { delta.x - state.motion.x, delta.y - state.motion.y, delta.z - state.motion.z };
    state.motion = delta;
    auto integrate = [&](float drive, float& offset, float& velocity) {
        // Two bounded substeps per 20 Hz game update. Damping remains stable at the upper profile limits.
        constexpr float dt = 0.025f;
        velocity -= drive * spring.strength / (2.f * dt);
        for (int i = 0; i < 2; ++i) {
            velocity = (velocity - dt * spring.stiffness * offset) / (1.f + dt * spring.damping);
            const float next = offset + dt * velocity;
            offset = std::clamp(next, -spring.limit, spring.limit);
            if (offset != next)
                velocity = 0.f;
        }
    };
    integrate(acceleration.x, state.offset.x, state.velocity.x);
    integrate(acceleration.y, state.offset.y, state.velocity.y);
    integrate(acceleration.z, state.offset.z, state.velocity.z);
    const float lengthSq =
        state.offset.x * state.offset.x + state.offset.y * state.offset.y + state.offset.z * state.offset.z;
    if (lengthSq > spring.limit * spring.limit) {
        const float scale = spring.limit / std::sqrt(lengthSq);
        state.offset.x *= scale;
        state.offset.y *= scale;
        state.offset.z *= scale;
    }
}
} // namespace PlayerSpringMotion
