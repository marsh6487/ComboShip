#include "BanjoSfx.h"

#include "BanjoMask.h"
#include "BanjoSfxDecode.h"
#include "banjo_rom.h"
#include "combo/audio/OptionalSfxMixer.h"

#include <libultraship/log/luslog.h>

#include <atomic>
#include <cmath>
#include <random>

namespace {
struct CueSample {
    uint16_t sound;
    unsigned pitch;
    unsigned volume;
    const char* name;
};

#if defined(MM_BUILD_DLL)
constexpr const char* kHost = "MM";
#elif defined(SOH_BUILD_DLL)
constexpr const char* kHost = "OoT";
#else
constexpr const char* kHost = "fixture";
#endif

// Sound IDs from the Banjo-Kazooie US bank. Pitch is in thousandths of
// the key-map rate, and volume is the original 15-bit voice level.
constexpr auto kSamples = std::to_array<CueSample>({
    { 0x70, 1000, 18000, "step" }, // The bank links the second layer.
    { 0x54, 1000, 25000, "jump" },          { 0x32, 1000, 26000, "roll" },
    { 0x49, 1000, 22000, "trot-step" },     { 0x44, 1117, 22000, "kazooie-out" },
    { 0x4E, 1240, 20000, "flap" },          { 0x47, 1000, 22000, "flap-effort" },
    { 0x0C, 700, 26000, "flight-liftoff" }, { 0x02, 650, 18000, "flight-wing" },
    { 0x50, 1300, 25000, "dart" },          { 0x45, 1200, 25000, "pound-fall" },
    { 0x13, 1000, 25000, "pound-impact" },  { 0x46, 1000, 22000, "forward-windup" },
    { 0x57, 1000, 22000, "forward-egg" },   { 0x3E, 1400, 22000, "rear-egg" },
    { 0x21, 1000, 18000, "egg-bounce" },    { 0x0D, 1650, 13000, "egg-break" },
    { 0x1B, 1000, 22000, "egg-blast" },     { 0x0F, 1000, 18000, "egg-splash" },
    { 0x33, 1000, 22000, "flip-launch" },   { 0x02, 558, 22000, "flip-swipe" },
});
static_assert(kSamples.size() == BANJO_SFX_COUNT);

constexpr std::array<uint16_t, 3> kJumpSounds{ kSamples[BANJO_SFX_JUMP].sound, 0x55, 0x56 };
constexpr std::array<size_t, kJumpSounds.size()> kJumpClips{ BANJO_SFX_JUMP, kSamples.size(), kSamples.size() + 1 };
constexpr size_t kClipCount = kSamples.size() + kJumpSounds.size() - 1;

// Separate voices keep a release cue from cutting off the earlier windup.
using Mixer = ComboOptionalSfx::Mixer<kClipCount, BANJO_SFX_COUNT, true, true>;
Mixer sMixer;
bool sBankPrepared;
size_t sLoadedCues;
size_t sNextJump;
std::atomic<bool> sResetJumpSequence;
std::minstd_rand sJumpPitchGenerator;

std::vector<int16_t> LoadClip(std::span<const uint8_t> rom, uint16_t sound, const CueSample& sample) {
    auto pcm = BanjoSfxDecode(rom, sound, sample.pitch);
    for (auto& frame : pcm) {
        frame = static_cast<int16_t>(static_cast<int32_t>(frame) * static_cast<int32_t>(sample.volume) / 32767);
    }
    return pcm;
}

void PrepareBank(std::span<const uint8_t> rom) {
    Mixer::Bank bank;
    for (size_t cue = 0; cue < kSamples.size(); ++cue) {
        const auto& sample = kSamples[cue];
        bank[cue] = LoadClip(rom, sample.sound, sample);
        if (!bank[cue].empty()) {
            ++sLoadedCues;
        }
    }
    bool alternateJumpReady = false;
    for (size_t variant = 1; variant < kJumpSounds.size(); ++variant) {
        auto& clip = bank[kJumpClips[variant]];
        clip = LoadClip(rom, kJumpSounds[variant], kSamples[BANJO_SFX_JUMP]);
        alternateJumpReady |= !clip.empty();
    }
    if (bank[BANJO_SFX_JUMP].empty() && alternateJumpReady) {
        ++sLoadedCues;
    }
    sMixer.SetBank(std::move(bank));
    sBankPrepared = true;
}

bool PlayJump(bool trace, uint16_t& sound, uint16_t pitchMilli) {
    if (sResetJumpSequence.exchange(false, std::memory_order_relaxed)) {
        sNextJump = 0;
    }
    // Match the original jump voice order and skip unavailable samples in a partial bank.
    for (size_t attempt = 0; attempt < kJumpSounds.size(); ++attempt) {
        const size_t variant = sNextJump;
        sNextJump = (sNextJump + 1) % kJumpSounds.size();
        if (sMixer.Play(kJumpClips[variant], BANJO_SFX_JUMP, trace, pitchMilli)) {
            sound = kJumpSounds[variant];
            return true;
        }
    }
    return false;
}
} // namespace

size_t BanjoSfx_Prepare(void) {
    if (!sBankPrepared) {
        const uint8_t* rom = BanjoRom_Get();
        if (rom != nullptr) {
            PrepareBank({ rom, BANJO_ROM_SIZE });
        }
    }
    return sLoadedCues;
}

void BanjoSfx_Play(BanjoSfxCue cue) {
    if (static_cast<unsigned>(cue) >= kSamples.size()) {
        return;
    }
    const bool trace = BanjoMask_IsActionTraceEnabled();
    uint16_t sound = kSamples[cue].sound;
    uint16_t pitchMilli = kSamples[cue].pitch;
    bool queued = false;
    if (BanjoSfx_Prepare() != 0) {
        if (cue == BANJO_SFX_JUMP) {
            // Banjo's native jump voice varies pitch on every takeoff.
            pitchMilli = std::uniform_int_distribution<unsigned>{ 930, 1090 }(sJumpPitchGenerator);
            queued = PlayJump(trace, sound, pitchMilli);
        } else {
            queued = sMixer.Play(cue, cue, trace);
        }
    }
    if (trace) {
        LUSLOG_INFO("[BanjoAction] %s cue=%s soundId=0x%02X queued=%d pitchMilli=%u", kHost, kSamples[cue].name,
                    static_cast<unsigned>(sound), queued, static_cast<unsigned>(pitchMilli));
    }
}

void BanjoSfx_Mix(int16_t* output, size_t frames, float gain) {
    if (std::isfinite(gain)) {
        const float volume = std::clamp(gain, 0.0f, 1.0f);
        const auto mixed = sMixer.Mix(output, frames, volume);
        if (mixed.any()) {
            for (size_t cue = 0; cue < kSamples.size(); ++cue) {
                if (mixed.test(cue)) {
                    LUSLOG_INFO("[BanjoAction] %s cue=%s pcmMixed=1 gain=%.3f", kHost, kSamples[cue].name, volume);
                }
            }
        }
    }
}

void BanjoSfx_Reset(void) {
    sMixer.Reset();
    sResetJumpSequence.store(true, std::memory_order_relaxed);
}
