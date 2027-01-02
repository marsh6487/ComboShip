#pragma once
#include "LivingFileSelectThumbnail.h"

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <utility>

// Local, cosmetic cache. Never store save data or depend on live save mutations.
// Data is kept alive for the whole game session because the renderer caches texture addresses.
class LivingFileSelectThumbnailCache {
  public:
    using Texture = std::array<uint8_t, LIVING_THUMB_BYTES>;

    explicit LivingFileSelectThumbnailCache(std::filesystem::path directory) : directory(std::move(directory)) {
    }

    const uint8_t* Find(int scene) {
        auto& entry = entries[scene];
        const auto now = std::chrono::steady_clock::now();
        if (!entry.valid && now >= entry.nextRead) {
            entry.nextRead = now + std::chrono::seconds(1);
            std::ifstream file(Path(scene), std::ios::binary);
            if (file.read(reinterpret_cast<char*>(entry.pixels.data()), entry.pixels.size()) &&
                file.peek() == std::char_traits<char>::eof() && Populated(entry.pixels)) {
                entry.valid = true;
            }
        }
        return entry.valid ? entry.pixels.data() : nullptr;
    }

    // Capture captures RGB5551 in big endian. Crop 320x240 to 320x~213, preserving aspect,
    // then sample the center of each destination pixel.
    bool Store(int scene, const uint8_t* frame) {
        if (Find(scene) != nullptr) {
            return true;
        }
        auto& entry = entries.at(scene);
        for (int y = 0; y < LIVING_THUMB_HEIGHT; ++y) {
            for (int x = 0; x < LIVING_THUMB_WIDTH; ++x) {
                const int sx = (2 * x + 1) * 320 / (2 * LIVING_THUMB_WIDTH);
                const int sy = 13 + (2 * y + 1) * 214 / (2 * LIVING_THUMB_HEIGHT);
                const int source = (sy * 320 + sx) * 2;
                const int target = (y * LIVING_THUMB_WIDTH + x) * 2;
                entry.pixels[target] = frame[source];
                entry.pixels[target + 1] = frame[source + 1] | 1;
            }
        }
        if (!Populated(entry.pixels)) {
            return false;
        }
        entry.valid = true;
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        if (!error) {
            auto target = Path(scene);
            // Unique temporary file is not needed: capture is serialized on the game thread.
            auto temp = target;
            temp += ".tmp";
            std::ofstream file(temp, std::ios::binary | std::ios::trunc);
            if (file.write(reinterpret_cast<const char*>(entry.pixels.data()), entry.pixels.size())) {
                file.close();
                std::filesystem::rename(temp, target, error);
            }
            std::filesystem::remove(temp, error);
        }
        return true;
    }

  private:
    struct Entry {
        alignas(8) Texture pixels{};
        bool valid = false;
        std::chrono::steady_clock::time_point nextRead{};
    };

    static bool Populated(const Texture& texture) {
        unsigned changes = 0;
        for (size_t i = 2; i < texture.size(); i += 2) {
            if (texture[i] != texture[0] || (texture[i + 1] & 0xFE) != (texture[1] & 0xFE)) {
                ++changes;
            }
        }
        // Reject blank/uninitialized, fade-to-black and single-color loading frames.
        return changes >= 64;
    }

    std::filesystem::path Path(int scene) const {
        return directory / (std::to_string(scene) + ".rgba5551");
    }

    std::filesystem::path directory;
    std::map<int, Entry> entries;
};
