#ifndef COMBO_AUDIO_DINS_FIRE_SFX_WAV_H
#define COMBO_AUDIO_DINS_FIRE_SFX_WAV_H

#include "DinsFireSfxSamples.h"
#include "Pcm16Wav.h"

namespace CwDinsAudio {

inline std::vector<int16_t> DecodeOverrideWav(std::span<const uint8_t> bytes) {
    return ComboPcm16Wav::Decode(bytes);
}

} // namespace CwDinsAudio
#endif
