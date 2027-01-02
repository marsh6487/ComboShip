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

// Only the standing fighter wait clip is corrected; leave the accepted
// Zelda run, sprint, combat frames, face word and upper body untouched.
// The legacy MHR wait track is adult-space. OoT's child mirror needs the
// authored 0.7036 scale; MM applies that scale at its private root draw.
static inline void GerudoPoc14_ComposeIdle(const s16* carry, s16* out, int frames, bool childMirror) {
    for (int frame = 0; frame < frames; ++frame) {
        const s16* src = carry + frame * 67;
        s16* dst = out + frame * 67;
        for (int channel = 0; channel < 67; ++channel)
            dst[channel] = src[channel];
        const float scale = childMirror ? .7036f : 1.f;
        for (int channel = 0; channel < 3; ++channel)
            dst[channel] = static_cast<s16>((src[channel] - (channel == 1 ? 200.f : 0.f)) * scale);
        // Ease the thigh splay/twist toward the approved native-rig gait's
        // neutral lateral angles. Retain the sagittal knee/leg rotations.
        dst[12] = static_cast<s16>(800.f + (src[12] - 800.f) * .5f);
        dst[13] = static_cast<s16>(src[13] * .5f);
        dst[21] = static_cast<s16>(-800.f + (src[21] + 800.f) * .5f);
        dst[22] = static_cast<s16>(src[22] * .5f);
    }
}
