#include "../menu/LivingFileSelectThumbnailCache.h"
#include <cassert>
#include <filesystem>
#include <string>

int main(int argc, char** argv) {
    assert(argc == 2);
    const auto directory = std::filesystem::path(argv[1]);
    LivingFileSelectThumbnailCache cache(directory);
    std::array<uint8_t, 320 * 240 * 2> frame{};
    assert(!cache.Find(7));
    assert(!cache.Store(7, frame.data()));
    for (int y = 0; y < 240; ++y) {
        for (int x = 0; x < 320; ++x) {
            const uint16_t texel = (static_cast<uint16_t>(x / 10) << 11) | (static_cast<uint16_t>(y / 4) << 5);
            const int offset = (y * 320 + x) * 2;
            frame[offset] = texel >> 8;
            frame[offset + 1] = texel & 0xFF;
        }
    }
    assert(cache.Store(7, frame.data()));
    const auto* pixels = cache.Find(7);
    assert(pixels);
    assert(pixels[1] & 1);
    assert(pixels[2] != pixels[(LIVING_THUMB_WIDTH - 1) * 2]);
    assert(cache.Store(7, frame.data()));
    assert(cache.Find(7) == pixels);
    assert(cache.Find(8) == nullptr);
    LivingFileSelectThumbnailCache reload(directory);
    assert(reload.Find(7));
    assert(std::equal(pixels, pixels + LIVING_THUMB_BYTES, reload.Find(7)));
    std::ofstream(directory / "9.rgba5551", std::ios::binary) << "bad";
    assert(!reload.Find(9));
    return 0;
}
