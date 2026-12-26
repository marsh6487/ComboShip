#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

#include "../../audio/AdpcmSample.h"
#include "bk_bytes.h"

namespace BanjoSfxBank {
using Bytes = std::span<const uint8_t>;

constexpr size_t kOutputRate = 32000;
constexpr size_t kMaxOutputFrames = kOutputRate * 8;
// The bank metadata says 22050, but the SFX player uses the AI rate and the key map.
constexpr double kNativeRate = 22000.0;
constexpr size_t kMaxWaveBytes = 65536;
constexpr size_t kMaxLayers = 24;

inline Bytes Slice(Bytes bytes, size_t offset, size_t size) {
    return offset <= bytes.size() && size <= bytes.size() - offset ? bytes.subspan(offset, size) : Bytes{};
}

inline Bytes Record(Bytes control, const uint8_t* field, size_t size) {
    const size_t offset = BkBytes_U32(field);
    return offset == 0 ? Bytes{} : Slice(control, offset, size);
}

inline bool MixWave(Bytes control, Bytes waves, Bytes sound, Bytes key, unsigned pitchMilli,
                    std::vector<int16_t>& output) {
    const Bytes wave = Record(control, sound.data() + 8, 20);
    if (wave.empty() || wave[8] != 0 || wave[9] != 0 || sound[13] > 127 || key[4] > 127) {
        return false;
    }
    const Bytes frames = Slice(waves, BkBytes_U32(wave.data()), BkBytes_U32(wave.data() + 4));
    const Bytes bookHeader = Record(control, wave.data() + 16, 8);
    if (frames.empty() || frames.size() > kMaxWaveBytes || bookHeader.empty()) {
        return false;
    }
    const uint32_t order = BkBytes_U32(bookHeader.data());
    const uint32_t predictors = BkBytes_U32(bookHeader.data() + 4);
    if (order != 2 || predictors < 1 || predictors > 16) {
        return false;
    }
    const size_t coefficientCount = predictors * 16;
    const Bytes book = Record(control, wave.data() + 16, 8 + coefficientCount * 2);
    if (book.empty()) {
        return false;
    }
    std::array<int16_t, 16 * 16> coefficients;
    for (size_t i = 0; i < coefficientCount; ++i) {
        coefficients[i] = BkBytes_S16(book.data() + 8 + i * 2);
    }

    size_t loopStart = 0;
    size_t loopEnd = 0;
    if (BkBytes_U32(wave.data() + 12) != 0) {
        const Bytes loop = Record(control, wave.data() + 12, 12);
        if (loop.empty()) {
            return false;
        }
        loopStart = BkBytes_U32(loop.data());
        loopEnd = BkBytes_U32(loop.data() + 4);
        if (loopStart >= loopEnd) {
            return false;
        }
    }
    const ComboAdpcm::DecodedSample decoded =
        ComboAdpcm::Decode({ frames.data(), frames.size(), 0, coefficients.data(), coefficientCount,
                             static_cast<int>(order), static_cast<int>(predictors), loopStart, loopEnd, 1.0 });
    if (decoded.pcm.empty()) {
        return false;
    }

    const int detune = key[5] < 128 ? key[5] : key[5] - 256;
    const int cents = key[4] * 100 + detune - 6000;
    const double step = kNativeRate / kOutputRate * (pitchMilli / 1000.0) * std::exp2(cents / 1200.0);
    // The original player schedules each chain layer at this delay relative to the initial cue.
    const size_t start = uint64_t{ key[1] } * 0x8235 * kOutputRate / 1'000'000;
    const double outputLength = std::ceil(decoded.pcm.size() / step);
    if (start >= kMaxOutputFrames || outputLength > kMaxOutputFrames - start) {
        return false;
    }
    const size_t count = static_cast<size_t>(outputLength);
    output.resize(std::max(output.size(), start + count));
    const double gain = sound[13] / 127.0;
    for (size_t i = 0; i < count; ++i) {
        const double position = i * step;
        const size_t first = std::min(static_cast<size_t>(position), decoded.pcm.size() - 1);
        const size_t second = std::min(first + 1, decoded.pcm.size() - 1);
        const double sample = decoded.pcm[first] + (decoded.pcm[second] - decoded.pcm[first]) * (position - first);
        const int32_t mixed = output[start + i] + static_cast<int32_t>(std::lround(sample * gain));
        output[start + i] = static_cast<int16_t>(std::clamp(mixed, -32768, 32767));
    }
    return true;
}
} // namespace BanjoSfxBank

// The normalized US ROM is supplied by BanjoRom_Load. Pitch is in thousandths
// of the original cue's key-map pitch. The result is mono PCM at the host rate.
inline std::vector<int16_t> BanjoSfxDecode(std::span<const uint8_t> rom, uint16_t soundId, unsigned pitchMilli) {
    using namespace BanjoSfxBank;
    if (rom.size() < 0x40 || BkBytes_U32(rom.data()) != 0x80371240 || rom[0x3E] != 'E' || rom[0x3F] > 1 ||
        pitchMilli == 0 || pitchMilli > 4000) {
        return {};
    }
    // The US ROM's soundfont1 control and wave sections end at soundfont2.
    constexpr size_t kControl = 0xD846C0;
    constexpr size_t kWaves = 0xD954B0;
    constexpr size_t kWavesEnd = 0xEA3EB0;
    constexpr size_t kRev1Shift = 0x35E0;
    const size_t revisionShift = rom[0x3F] == 1 ? kRev1Shift : 0;
    const Bytes control = Slice(rom, kControl + revisionShift, kWaves - kControl);
    const Bytes waves = Slice(rom, kWaves + revisionShift, kWavesEnd - kWaves);
    if (control.empty() || waves.empty() || BkBytes_U16(control.data()) != 0x4231 ||
        BkBytes_U16(control.data() + 2) != 1) {
        return {};
    }
    const Bytes bank = Record(control, control.data() + 4, 16);
    if (bank.empty() || BkBytes_U16(bank.data()) != 1 || bank[2] != 0) {
        return {};
    }
    const Bytes instrument = Record(control, bank.data() + 12, 16);
    if (instrument.empty() || instrument[3] != 0) {
        return {};
    }
    const size_t soundCount = BkBytes_U16(instrument.data() + 14);
    const Bytes soundTable = Record(control, bank.data() + 12, 16 + soundCount * 4);
    if (soundTable.empty()) {
        return {};
    }

    std::vector<int16_t> output;
    for (size_t layer = 0; layer < kMaxLayers && soundId < soundCount; ++layer) {
        const Bytes sound = Record(control, soundTable.data() + 16 + soundId * 4, 16);
        if (sound.empty() || sound[14] != 0) {
            return {};
        }
        const Bytes key = Record(control, sound.data() + 4, 6);
        if (key.empty() || !MixWave(control, waves, sound, key, pitchMilli, output)) {
            return {};
        }
        const uint16_t next = key[0] + (key[2] & 0xC0) * 4;
        if (next == 0) {
            return output;
        }
        soundId = next - 1;
    }
    return {};
}
