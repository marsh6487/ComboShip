#pragma once
#include "fast/FieldWater.h"
#include "fast/FieldSkyHost.h"

namespace Fast::FieldSky {
constexpr float Material = 24.f;
inline std::shared_ptr<const FieldWater::IceLayers> Atlas() {
    static const auto atlas = [] {
        static constexpr const char* chunks[] = {
#include "fast/FieldSkyAtlas.inc"
        };
        std::vector<uint8_t> bytes;
        unsigned bits = 0, count = 0;
        for (const char* chunk : chunks) {
            for (const char* c = chunk; *c && *c != '='; ++c) {
                const unsigned v = *c >= 'A' && *c <= 'Z'   ? *c - 'A'
                                   : *c >= 'a' && *c <= 'z' ? *c - 'a' + 26
                                   : *c >= '0' && *c <= '9' ? *c - '0' + 52
                                   : *c == '+'              ? 62
                                                            : 63;
                bits = (bits << 6) | v;
                count += 6;
                if (count >= 8) {
                    count -= 8;
                    bytes.push_back(uint8_t(bits >> count));
                }
            }
        }
        auto tile = std::make_shared<FieldWater::IceLayers>();
        tile->size = 1024;
        tile->rg.reserve(2u * tile->size * tile->size);
        for (size_t i = 0; i < bytes.size();) {
            const unsigned code = bytes[i++];
            const unsigned n = (code & 127u) + 1;
            if (code >= 128) {
                if (i >= bytes.size())
                    break;
                tile->rg.insert(tile->rg.end(), n, bytes[i++]);
            } else {
                if (i + n > bytes.size())
                    break;
                tile->rg.insert(tile->rg.end(), bytes.begin() + i, bytes.begin() + i + n);
                i += n;
            }
        }
        if (tile->rg.size() != 2u * tile->size * tile->size)
            return std::shared_ptr<const FieldWater::IceLayers>{};
        return std::shared_ptr<const FieldWater::IceLayers>(tile);
    }();
    return atlas;
}

inline void Build(FieldWater::Batch& batch, unsigned flags, uint32_t frame, uint16_t clock, uint32_t rgb, bool invertY,
                  bool d3d, int cloudStrength = 100, int starStrength = 100) {
    batch.lightMode = true;
    batch.rainOverlay = true;
    batch.iceLayers = Atlas();
    if (!batch.iceLayers)
        return;
    auto& u = batch.params;
    // Host phase now survives scene changes: do not wrap it every two
    // hours and flash to a different cloud field in long sessions.
    u.eyeTime[3] = float(frame) * .05f;
    u.wetness[0] = float(flags & 255u) / 255.f;
    u.wetness[1] = float((flags >> 8) & 3u);
    u.wetness[3] = float((flags >> 10) & 1u);
    u.lightPosition[0][0] = float(clock) / 65536.f;
    u.lightPosition[0][1] = float((flags >> 11) & 31u) / 31.f;
    u.lightPosition[0][2] = Gain(cloudStrength);
    u.lightPosition[0][3] = Gain(starStrength);
    u.lightColor[0][0] = float((rgb >> 16) & 255u) / 255.f;
    u.lightColor[0][1] = float((rgb >> 8) & 255u) / 255.f;
    u.lightColor[0][2] = float(rgb & 255u) / 255.f;
    u.lightColor[0][3] = (rgb & FIELD_SKY_MARKET_BACKGROUND) ? 1.f : 0.f;
    // The quad is emitted before room geometry, without writing depth.
    // Preserve the viewport and let native actors draw in front of it.
    for (const auto& xy :
         std::array<std::array<float, 2>, 6>{ { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } } }) {
        FieldWater::Vertex v{ { xy[0], invertY ? -xy[1] : xy[1], d3d ? 0.f : -1.f, 1.f },
                              { xy[0], xy[1], 0.f },
                              Material };
        batch.vertices.push_back(v);
    }
}
} // namespace Fast::FieldSky
