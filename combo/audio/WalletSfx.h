#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <utility>
#include <vector>

namespace ComboWalletSfx {

// Indices in the optional bank, not PickupSfxCue values: foreign item receipts
// must keep their original cue IDs and sentinel.
enum Cue { CountUp, CountUpEnd, CountDown, CountDownEnd, Max, CueCount };

inline Cue Select(int before, int after, int remaining, int capacity) {
    if (after > before) {
        if (capacity > 0 && after >= capacity) {
            return Max;
        }
        return remaining > 0 ? CountUp : CountUpEnd;
    }
    if (after < before) {
        return remaining < 0 && after > 0 ? CountDown : CountDownEnd;
    }
    return CueCount;
}

// A visible display step has cadence independent of the length of its
// authored clip. The game thread queues events; the audio thread starts
// each onset on the 32 kHz sample clock, retaining a bounded set of tails.
// Never loop sound simply because an accumulator is still nonzero.
class Player {
  public:
    using Bank = std::array<std::vector<int16_t>, CueCount>;
    static constexpr uint64_t CoalesceSamples = 320; // 10 ms to combine native and fast hooks
    static constexpr uint64_t StepSamples = 960;     // 30 ms minimum separation
    static constexpr uint32_t UnknownFrame = UINT32_MAX;

    void SetBank(Bank bank) {
        std::lock_guard lock(mMutex);
        mBank = std::move(bank);
        Clear();
    }

    bool Update(int before, int after, int remaining, int capacity, uint32_t frame) {
        const Cue cue = Select(before, after, remaining, capacity);
        if (cue == CueCount)
            return false; // No new audible step; existing tails and final chime finish.
        std::lock_guard lock(mMutex);
        if (mBank[cue].empty()) {
            Clear();
            return false; // Keep the native fallback for missing assets.
        }
        if (frame != UnknownFrame && frame == mLastFrame && Direction(mLastCue) == Direction(cue) && IsCount(cue)) {
            return true; // The native or accelerated callback already supplied this visible step.
        }
        if (!mPending.empty() && frame != UnknownFrame && mPending.back().frame == frame &&
            Direction(mPending.back().cue) == Direction(cue) && IsCount(mPending.back().cue)) {
            // Both callbacks can report changed balances in one game frame.
            // A final or full-wallet cue replaces that frame's ordinary tick.
            mPending.back().cue = cue;
            mLastCue = cue;
            return true;
        }
        // A stalled audio device must not accumulate unbounded delayed sound.
        if (mPending.size() >= 256) {
            Clear();
            return false;
        }
        mPending.push_back({ cue, frame, mClock + CoalesceSamples });
        mLastFrame = frame;
        mLastCue = cue;
        return true;
    }

    void Mix(int16_t* output, size_t frames, float gain) {
        std::lock_guard lock(mMutex);
        if (mPending.empty() &&
            std::all_of(mVoices.begin(), mVoices.end(), [](const Voice& v) { return v.cue == CueCount; })) {
            mClock += frames;
            return;
        }
        for (size_t i = 0; i < frames; ++i, ++mClock) {
            if (!mPending.empty() && mClock >= mPending.front().ready && mClock >= mNextPulse) {
                Start(mPending.front().cue);
                mPending.pop_front();
                mNextPulse = mClock + StepSamples;
            }
            int32_t sum = 0;
            unsigned active = 0;
            for (auto& voice : mVoices) {
                if (voice.cue == CueCount)
                    continue;
                const auto& clip = mBank[voice.cue];
                sum += clip[voice.position++];
                ++active;
                if (voice.position == clip.size())
                    voice = {};
            }
            if (!active)
                continue;
            // Keep the single-cue gain unchanged, with modest headroom for
            // overlapping tails rather than restarting or hard clipping them.
            const float headroom = std::max(1.0f, float(active) * .55f);
            const int32_t sample = static_cast<int32_t>(float(sum) * gain / headroom);
            for (unsigned channel = 0; channel < 2; ++channel) {
                auto& dst = output[i * 2 + channel];
                dst = static_cast<int16_t>(std::clamp(int32_t(dst) + sample, -32768, 32767));
            }
        }
    }

    void Reset() {
        std::lock_guard lock(mMutex);
        Clear();
    }

  private:
    struct Event {
        Cue cue;
        uint32_t frame;
        uint64_t ready;
    };
    struct Voice {
        Cue cue = CueCount;
        size_t position = 0;
        uint64_t start = 0;
    };
    static bool IsCount(Cue cue) {
        return cue == CountUp || cue == CountDown;
    }
    static int Direction(Cue cue) {
        return cue == CountDown || cue == CountDownEnd ? -1 : 1;
    }

    void Start(Cue cue) {
        auto slot = std::find_if(mVoices.begin(), mVoices.end(), [](const Voice& v) { return v.cue == CueCount; });
        if (slot == mVoices.end()) {
            // Prefer reclaiming the oldest ordinary tail over interrupting
            // an end/max chime. The newest onset is never suppressed.
            slot = std::min_element(mVoices.begin(), mVoices.end(), [](const Voice& a, const Voice& b) {
                if (IsCount(a.cue) != IsCount(b.cue))
                    return IsCount(a.cue);
                return a.start < b.start;
            });
        }
        *slot = { cue, 0, mClock };
    }

    void Clear() {
        mPending.clear();
        mVoices = {};
        mClock = mNextPulse = 0;
        mLastFrame = UnknownFrame;
        mLastCue = CueCount;
    }

    std::mutex mMutex;
    Bank mBank{};
    std::deque<Event> mPending;
    std::array<Voice, 6> mVoices{};
    uint64_t mClock = 0, mNextPulse = 0;
    uint32_t mLastFrame = UnknownFrame;
    Cue mLastCue = CueCount;
};

} // namespace ComboWalletSfx
