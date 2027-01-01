#pragma once
// 67 native words: root translation, 21 rotations, one face word.
// Keep approved lower-body/root motion and the legacy combat timing/face word.
// A private armed upper-body clip has constant wrist-local transforms. If the
// optional clip is absent, retain the original combat carry, never the free-run arms.
static inline void GerudoPoc14_ComposeRun(const s16* gait, const s16* carry, const s16* armed, s16* out) {
    for (int frame = 0; frame < 20; ++frame) {
        for (int channel = 0; channel < 67; ++channel) {
            const s16* source = channel < 30 ? gait : ((channel < 66 && armed) ? armed : carry);
            out[frame * 67 + channel] = source[frame * 67 + channel];
        }
    }
}
