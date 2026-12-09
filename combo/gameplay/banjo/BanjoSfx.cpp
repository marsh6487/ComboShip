#include "BanjoSfx.h"

#include "BanjoSfxDecode.h"
#include "banjo_rom.h"
#include "combo/audio/OptionalSfxMixer.h"

#include <cmath>

namespace {
struct CueSample {
    uint16_t sound;
    unsigned pitch;
    unsigned volume;
};

// Sound IDs from the Banjo-Kazooie US bank. Pitch is in thousandths of
// the key-map rate, and volume is the original 15-bit voice level.
constexpr auto kSamples = std::to_array<CueSample>({
    { 0x70, 1000, 18000 }, // Footstep (bank links the second layer)
    { 0x54, 1000, 25000 }, // Jump
    { 0x32, 1000, 26000 }, // Roll
    { 0x49, 1000, 22000 }, // Talon Trot step
    { 0x44, 1000, 22000 }, // Kazooie out of the backpack
    { 0x4E, 1240, 20000 }, // Feathery Flap
    { 0x47, 1000, 22000 }, // Flap effort
    { 0x0C, 700, 26000 },  // Flight liftoff
    { 0x02, 650, 18000 },  // Sustained flight wing stroke
    { 0x50, 1300, 25000 }, // Beak Bomb
    { 0x45, 1200, 25000 }, // Beak Buster descent
    { 0x13, 1000, 25000 }, // Beak Buster impact
    { 0x46, 1000, 22000 }, // Forward egg windup
    { 0x57, 1000, 22000 }, // Forward egg release
    { 0x3E, 1400, 22000 }, // Rear egg release
    { 0x21, 1000, 18000 }, // Egg bounce
    { 0x0D, 1650, 13000 }, // Egg shell breaking
    { 0x1B, 1000, 22000 }, // Grenade egg explosion
    { 0x0F, 1000, 18000 }, // Egg entering water
});
static_assert(kSamples.size() == BANJO_SFX_COUNT);

// Separate voices keep a release cue from cutting off the earlier windup.
using Mixer = ComboOptionalSfx::Mixer<BANJO_SFX_COUNT, BANJO_SFX_COUNT>;
Mixer sMixer;
bool sBankPrepared;
size_t sLoadedCues;

void PrepareBank(std::span<const uint8_t> rom) {
    Mixer::Bank bank;
    for (size_t cue = 0; cue < kSamples.size(); ++cue) {
        const auto& sample = kSamples[cue];
        bank[cue] = BanjoSfxDecode(rom, sample.sound, sample.pitch);
        if (!bank[cue].empty()) {
            ++sLoadedCues;
        }
        for (auto& frame : bank[cue]) {
            frame = static_cast<int16_t>(static_cast<int32_t>(frame) * static_cast<int32_t>(sample.volume) / 32767);
        }
    }
    sMixer.SetBank(std::move(bank));
    sBankPrepared = true;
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
    if (static_cast<unsigned>(cue) < kSamples.size() && BanjoSfx_Prepare() != 0) {
        sMixer.Play(cue, cue);
    }
}

void BanjoSfx_Mix(int16_t* output, size_t frames, float gain) {
    if (std::isfinite(gain)) {
        sMixer.Mix(output, frames, std::clamp(gain, 0.0f, 1.0f));
    }
}

void BanjoSfx_Reset(void) {
    sMixer.Reset();
}
