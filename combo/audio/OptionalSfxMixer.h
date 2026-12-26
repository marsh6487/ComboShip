#pragma once

#include <algorithm>
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <mutex>
#include <utility>
#include <vector>

namespace ComboOptionalSfx {

// Each cue group has one voice. Camera and companion speech can overlap.
template <size_t ClipCount, size_t VoiceCount, bool TrackOutput = false, bool VariablePitch = false> class Mixer {
  public:
    using Bank = std::array<std::vector<int16_t>, ClipCount>;

    void SetBank(Bank bank) {
        std::lock_guard lock(mMutex);
        mBank = std::move(bank);
        mVoices = {};
    }

    bool Play(size_t clip, size_t voice, bool reportOutput = false, uint16_t pitchMilli = 1000) {
        std::lock_guard lock(mMutex);
        if (mBank[clip].empty() || (VariablePitch && pitchMilli == 0)) {
            return false;
        }
        mVoices[voice] = { &mBank[clip], 0, TrackOutput && reportOutput, pitchMilli };
        return true;
    }

    // Keep an in-progress clip playing when the game requests it again on the
    // next frame. A different cue replaces it, and a finished clip can repeat.
    bool PlayIfIdleOrDifferent(size_t clip, size_t voice) {
        std::lock_guard lock(mMutex);
        if (mBank[clip].empty()) {
            return false;
        }
        if (mVoices[voice].clip != &mBank[clip]) {
            mVoices[voice] = { &mBank[clip], 0, false, 1000 };
        }
        return true;
    }

    std::bitset<VoiceCount> Mix(int16_t* output, size_t frames, float gain) {
        std::bitset<VoiceCount> reachedOutput;
        std::lock_guard lock(mMutex);
        for (size_t voiceIndex = 0; voiceIndex < mVoices.size(); ++voiceIndex) {
            auto& voice = mVoices[voiceIndex];
            if (voice.clip == nullptr) {
                continue;
            }
            if constexpr (VariablePitch) {
                if (voice.pitchMilli != 1000) {
                    MixPitchedVoice(voice, voiceIndex, output, frames, gain, reachedOutput);
                    continue;
                }
            }
            const size_t count = std::min(frames, voice.clip->size() - voice.position);
            for (size_t i = 0; i < count; ++i) {
                const int32_t sample = static_cast<int32_t>((*voice.clip)[voice.position++] * gain);
                MixStereoFrame(voice, voiceIndex, output + i * 2, sample, reachedOutput);
            }
            if (voice.position == voice.clip->size()) {
                voice = {};
            }
        }
        return reachedOutput;
    }

    void Stop(size_t voice) {
        std::lock_guard lock(mMutex);
        mVoices[voice] = {};
    }

    void StopIfPlaying(size_t voice, std::initializer_list<size_t> clips) {
        std::lock_guard lock(mMutex);
        for (size_t clip : clips) {
            if (mVoices[voice].clip == &mBank[clip]) {
                mVoices[voice] = {};
                break;
            }
        }
    }

    void Reset() {
        std::lock_guard lock(mMutex);
        mVoices = {};
    }

  private:
    struct Voice {
        const std::vector<int16_t>* clip = nullptr;
        size_t position = 0;
        bool reportOutput = false;
        uint16_t pitchMilli = 1000;
        uint16_t phaseMilli = 0;
    };

    static void MixStereoFrame(Voice& voice, size_t voiceIndex, int16_t* output, int32_t sample,
                               std::bitset<VoiceCount>& reachedOutput) {
        for (size_t channel = 0; channel < 2; ++channel) {
            const int16_t mixed = static_cast<int16_t>(std::clamp(output[channel] + sample, -32768, 32767));
            if constexpr (TrackOutput) {
                if (voice.reportOutput && output[channel] != mixed) {
                    reachedOutput.set(voiceIndex);
                    voice.reportOutput = false;
                }
            }
            output[channel] = mixed;
        }
    }

    static void MixPitchedVoice(Voice& voice, size_t voiceIndex, int16_t* output, size_t frames, float gain,
                                std::bitset<VoiceCount>& reachedOutput) {
        const auto& pcm = *voice.clip;
        for (size_t frame = 0; frame < frames && voice.position < pcm.size(); ++frame) {
            const int32_t first = pcm[voice.position];
            const int32_t second = pcm[std::min(voice.position + 1, pcm.size() - 1)];
            const float sample = first + (second - first) * (voice.phaseMilli / 1000.0f);
            MixStereoFrame(voice, voiceIndex, output + frame * 2, static_cast<int32_t>(sample * gain), reachedOutput);
            const uint32_t advance = voice.phaseMilli + voice.pitchMilli;
            voice.position += advance / 1000;
            voice.phaseMilli = advance % 1000;
        }
        if (voice.position >= pcm.size()) {
            voice = {};
        }
    }

    std::mutex mMutex;
    Bank mBank;
    std::array<Voice, VoiceCount> mVoices{};
};

} // namespace ComboOptionalSfx
