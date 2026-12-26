#pragma once

#include <cstddef>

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

// No separate game-thread state: the mixer's voice identifies the active cue
// under the same lock used by its worker-thread Mix and Reset operations.
template <typename Mixer>
bool Update(Mixer& mixer, size_t base, size_t voice, int before, int after, int remaining, int capacity) {
    const Cue cue = Select(before, after, remaining, capacity);
    if (cue == CueCount) {
        // Do not truncate a terminal chime on the first idle frame.
        mixer.StopIfPlaying(voice, { base + CountUp, base + CountDown });
        return false;
    }

    const bool counting = cue == CountUp || cue == CountDown;
    const bool played = counting ? mixer.PlayIfIdleOrDifferent(base + cue, voice) : mixer.Play(base + cue, voice);
    if (!played) {
        // Missing assets preserve native counting, not a stale opposite-direction clip.
        mixer.Stop(voice);
    }
    return played;
}

} // namespace ComboWalletSfx
