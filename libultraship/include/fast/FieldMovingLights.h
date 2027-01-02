#pragma once
#include "fast/FieldWater.h"

namespace Fast::FieldWater {
// Four extra lights use the secondary constants of the fog program only.
// Water, ice and wetness keep the shelter grid in their own draws.
struct MovingLights {
    struct Entry {
        std::array<float, 4> position{}, color{};
        float score = 0;
        unsigned kind = 0;
    };
    std::array<Entry, 4> entries{};
    unsigned count = 0;
    unsigned groups = 0;
    // A packet can have either current+color or previous+current+color.
    unsigned phase = 0;
    std::array<float, 3> previous{}, current{};

    static std::array<float, 3> Decode(uint16_t x, uint32_t yz) {
        return { float(int16_t(x)) / 60.f, -float(int16_t(yz)) / 60.f, float(int16_t(yz >> 16)) / 60.f };
    }
    static float Distance(const float* a, const float* b) {
        const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
        return x * x + y * y + z * z;
    }
    void Read(unsigned field, uint16_t lo, uint32_t value, float t, const Uniforms& camera) {
        if (!groups)
            return;
        if (field == FIELD_EMITTER_FROM) {
            previous = Decode(lo, value);
            phase = 1;
            return;
        }
        if (field == FIELD_EMITTER_POSITION) {
            current = Decode(lo, value);
            if (phase == 1 && Distance(current.data(), previous.data()) < 19.f) {
                for (unsigned i = 0; i < 3; ++i)
                    current[i] = previous[i] + (current[i] - previous[i]) * std::clamp(t, 0.f, 1.f);
            }
            phase = 2;
            return;
        }
        const bool complete = phase == 2 && field == FIELD_EMITTER_COLOR;
        phase = 0;
        const unsigned kind = lo & FIELD_EMITTER_MASK, radius = lo & 4095u;
        if (!complete || !(groups & kind) || (kind & (kind - 1u)) || !radius || radius > 600 || !(value & 255u) ||
            !(value >> 8))
            return;
        const float d2 = Distance(current.data(), camera.eyeTime);
        if (!(d2 < 38.f * 38.f))
            return;
        const float gain = float(value & 255u) / 255.f * std::clamp((38.f - std::sqrt(d2)) * .125f, 0.f, 1.f);
        Entry e{};
        e.position = { current[0], current[1], current[2], float(radius) / 60.f };
        e.color = { float(value >> 24) / 255.f, float((value >> 16) & 255u) / 255.f, float((value >> 8) & 255u) / 255.f,
                    gain };
        e.kind = kind;
        // Prefer nearby, bright sources and reserve the local form in busy rooms.
        e.score = gain * (kind == FIELD_EMITTER_FORM ? 4.f : 1.f) * float(radius) / (25.f + d2);
        unsigned slot = count;
        for (unsigned i = 0; i < count; ++i) {
            if (entries[i].kind == kind && Distance(entries[i].position.data(), current.data()) < .04f) {
                if (entries[i].score < e.score)
                    entries[i] = e;
                return;
            }
        }
        if (count == entries.size()) {
            slot = 0;
            for (unsigned i = 1; i < count; ++i)
                if (entries[i].score < entries[slot].score)
                    slot = i;
            if (entries[slot].score >= e.score)
                return;
        } else {
            ++count;
        }
        entries[slot] = e;
    }
    void Pack(Shelter& dst, const Uniforms& native) const {
        dst.origin[0] = float(count);
        unsigned duplicates = 0;
        for (unsigned i = 0; i < count; ++i) {
            const auto& e = entries[i];
            std::copy_n(e.position.data(), 4, &dst.top[8 * i]);
            std::copy_n(e.color.data(), 4, &dst.top[8 * i + 4]);
            for (unsigned j = 0; j < 4; ++j)
                if (native.lightPosition[j][3] > 0.f && Distance(e.position.data(), native.lightPosition[j]) < .08f)
                    duplicates |= 1u << j;
        }
        dst.origin[1] = float(duplicates);
    }
};
} // namespace Fast::FieldWater
