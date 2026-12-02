#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace SummerCicadas {
inline constexpr char kEnabledCvar[] = "gAudioEditor.SummerCicadas";

class Mixer {
  public:
    void SetActive(bool active) {
        mActive = active;
    }

    void Mix(int16_t* stereo, size_t frames, float volume) {
        if (stereo == nullptr || (!mActive && mFade == 0)) {
            return;
        }
        if (!(volume > 0.0f)) {
            mFade = 0;
            return;
        }

        const float gain = std::min(volume, 1.0f) * (1800.0f / kFadeFrames);
        const int fadeStep = mActive ? 1 : -1;
        for (size_t frame = 0; frame < frames; ++frame) {
            mFade = std::clamp(mFade + fadeStep, 0, kFadeFrames);
            if (mFade == 0) {
                *this = {};
                return;
            }
            const float nearby = RenderCall(mNearbyFrame, 2.1f, 3900.0f, 88.0f);
            const float distant = RenderCall(mDistantFrame, 1.6f, 4700.0f, 109.0f) * 0.6f;
            const float level = gain * mFade;
            Add(stereo[frame * 2], (nearby + distant * 0.45f) * level);
            Add(stereo[frame * 2 + 1], (nearby * 0.6f + distant) * level);
            mNearbyFrame = (mNearbyFrame + 1) % (kSampleRate * 17 / 4);
            mDistantFrame = (mDistantFrame + 1) % (kSampleRate * 33 / 5);
        }
    }

  private:
    // Both native PCM workers mix stereo at 32 kHz.
    static constexpr int kSampleRate = 32000;
    static constexpr int kFadeFrames = kSampleRate * 60 / 1000;

    static float RenderCall(int frame, float duration, float frequency, float pulseRate) {
        const float time = static_cast<float>(frame) / kSampleRate;
        if (time >= duration) {
            return 0.0f;
        }

        // A slightly rising rasp with a fast pulse and a soft start and release.
        constexpr float kTau = 6.2831853f;
        const float envelope = std::min({ 1.0f, time * 9.0f, (duration - time) * 5.0f });
        const float pulse = kTau * time * pulseRate;
        const float rattle = 0.46f + 0.36f * std::sin(pulse) + 0.18f * std::sin(pulse * 2.03f);
        const float phase = kTau * time * (frequency + 23.0f * time);
        const float carrier =
            0.52f * std::sin(phase) + 0.32f * std::sin(phase * 1.19f) + 0.16f * std::sin(phase * 1.36f);
        return envelope * rattle * carrier;
    }

    static void Add(int16_t& sample, float contribution) {
        sample = static_cast<int16_t>(std::clamp(sample + static_cast<int>(contribution), -32768, 32767));
    }

    bool mActive = false;
    int mFade = 0;
    int mNearbyFrame = 0;
    int mDistantFrame = kSampleRate * 3;
};
} // namespace SummerCicadas
