// Compiled once in each host so the active game's mixer and archive view stay together.
#include "PickupSfx.h"

#include "OptionalSfxArchive.h"
#include "OptionalSfxMixer.h"
#include "Pcm16Wav.h"
#include "WalletSfx.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <exception>

namespace {
constexpr size_t kPickupCueCount = static_cast<size_t>(PICKUP_SFX_COUNT);
constexpr std::array<const char*, kPickupCueCount + ComboWalletSfx::CueCount> kPickupPaths = {
    "audio/comboship/pickups/heart.wav",         "audio/comboship/pickups/rupee_green.wav",
    "audio/comboship/pickups/rupee_blue.wav",    "audio/comboship/pickups/rupee_red.wav",
    "audio/comboship/pickups/rupee_silver.wav",  "audio/comboship/pickups/ammo.wav",
    "audio/comboship/pickups/magic_refill.wav",  "audio/comboship/wallet/count_up.wav",
    "audio/comboship/wallet/count_up_end.wav",   "audio/comboship/wallet/count_down.wav",
    "audio/comboship/wallet/count_down_end.wav", "audio/comboship/wallet/max.wav",
};
constexpr size_t kFirstRupeeVoice = 3;
constexpr size_t kRupeeVoices = 3;
using PickupMixer = ComboOptionalSfx::Mixer<kPickupCueCount, kFirstRupeeVoice + kRupeeVoices>;
PickupMixer sPickupMixer;
ComboWalletSfx::Player sWalletPlayer;
size_t sNextRupeeVoice = 0;

#ifdef MM_BUILD_DLL
constexpr const char* kPickupGame = "mm";
#else
constexpr const char* kPickupGame = "oot";
#endif
} // namespace

void PickupSfx_Init() {
    const auto archives = ComboOptionalSfx::OwnArchives(kPickupGame);
    PickupMixer::Bank bank{};
    ComboWalletSfx::Player::Bank wallet{};
    if (archives) {
        for (size_t cue = 0; cue < kPickupPaths.size(); ++cue) {
            try {
                const auto path = kPickupPaths[cue];
                if (archives->HasFile(path)) {
                    const auto file = archives->LoadFile(path);
                    if (file && file->Buffer) {
                        const auto& bytes = *file->Buffer;
                        auto decoded = ComboPcm16Wav::Decode(
                            std::span(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()));
                        if (cue < kPickupCueCount)
                            bank[cue] = std::move(decoded);
                        else
                            wallet[cue - kPickupCueCount] = std::move(decoded);
                    }
                }
            } catch (const std::exception&) {
                // An unreadable entry leaves the corresponding native cue available.
            }
        }
    }
    const auto loaded = std::count_if(bank.begin(), bank.end(), [](const auto& clip) { return !clip.empty(); });
    const auto walletLoaded =
        std::count_if(wallet.begin(), wallet.end(), [](const auto& clip) { return !clip.empty(); });
    SPDLOG_INFO("[PickupSfx] {} loaded {}/{} cues (ammo: {}, magic jar: {}, wallet: {}/{})", kPickupGame,
                loaded + walletLoaded, kPickupPaths.size(), !bank[PICKUP_SFX_AMMO].empty(),
                !bank[PICKUP_SFX_MAGIC_REFILL].empty(), walletLoaded, static_cast<int>(ComboWalletSfx::CueCount));
    sPickupMixer.SetBank(std::move(bank));
    sWalletPlayer.SetBank(std::move(wallet));
    sNextRupeeVoice = 0;
}

extern "C" bool PickupSfx_TryPlay(PickupSfxCue cue) {
    switch (cue) {
        case PICKUP_SFX_HEART:
            return sPickupMixer.Play(cue, 0);
        case PICKUP_SFX_AMMO:
            return sPickupMixer.Play(cue, 1);
        case PICKUP_SFX_MAGIC_REFILL:
            return sPickupMixer.Play(cue, 2);
        case PICKUP_SFX_RUPEE_GREEN:
        case PICKUP_SFX_RUPEE_BLUE:
        case PICKUP_SFX_RUPEE_RED:
        case PICKUP_SFX_RUPEE_SILVER:
            break;
        default:
            return false;
    }
    // Pickup requests originate on the game thread. A short coin trail can overlap
    // the last few tails without cutting them off at every pickup.
    const size_t voice = kFirstRupeeVoice + sNextRupeeVoice;
    if (!sPickupMixer.Play(cue, voice) &&
        (cue != PICKUP_SFX_RUPEE_SILVER || !sPickupMixer.Play(PICKUP_SFX_RUPEE_RED, voice))) {
        return false;
    }
    sNextRupeeVoice = (sNextRupeeVoice + 1) % kRupeeVoices;
    return true;
}

extern "C" bool PickupSfx_UpdateWallet(int before, int after, int remaining, int capacity, uint32_t frame) {
    return sWalletPlayer.Update(before, after, remaining, capacity, frame);
}

void PickupSfx_Mix(int16_t* output, size_t frames) {
#ifdef MM_BUILD_DLL
    const float master = CVarGetFloat("gSettings.Audio.MasterVolume", 0.4f);
    const float sfx = CVarGetFloat("gSettings.Audio.SoundEffectsVolume", 1.0f);
#else
    const float master = CVarGetInteger("gSettings.Volume.Master", 40) / 100.0f;
    const float sfx = CVarGetInteger("gSettings.Volume.SFX", 100) / 100.0f;
#endif
    const float gain = std::isfinite(master) && std::isfinite(sfx)
                           ? std::clamp(master, 0.0f, 1.0f) * std::clamp(sfx, 0.0f, 1.0f)
                           : 0.0f;
    sPickupMixer.Mix(output, frames, gain);
    sWalletPlayer.Mix(output, frames, gain);
}

void PickupSfx_Reset() {
    sPickupMixer.Reset();
    sWalletPlayer.Reset();
}
