#include "NaviAudio.h"

#include "CompanionStyle.h"
#include "MidnaAudioResources.h"
#include "2s2h/Enhancements/Audio/TradingPostVoice.h"
#include "audio/OptionalSfxArchive.h"
#include "audio/OptionalSfxMixer.h"
#include "audio/TradingPostVoiceClips.h"
#include "audio/TwilightPrincessTargeting.h"
#include <array>
#include <utility>

namespace {
enum Clip {
    CameraCue,
    Hello,
    WatchOut,
    Look,
    Hey,
    Listen,
    FirstTradingPostClip,
    ClipCount = FirstTradingPostClip + MM_TRADING_POST_VOICE_COUNT,
};
enum Voice { CameraVoice, Speech, ShopkeeperSpeech, VoiceCount };
ComboOptionalSfx::Mixer<ClipCount, VoiceCount> sMixer;

std::vector<int16_t> ReadNaviCue(const std::shared_ptr<Ship::ArchiveManager>& mmArchives,
                                 const std::shared_ptr<Ship::ArchiveManager>& ootArchives, const char* path) {
    // 2Ship already mounts a supplied OoT extraction below its MM archives for NEI.
    // Combo can also use the separately registered OoT manager (including MQ).
    for (const auto& archives : { mmArchives, ootArchives }) {
        if (archives && archives->HasFile(path)) {
            const auto clip = ComboOptionalSfx::ReadClip(archives->LoadFile(path));
            if (!clip.empty()) {
                // OoT soundfont 0 tunes Navi's voices to 0.5 (16 kHz). Convert once for the 32 kHz mixer.
                return ComboOptionalSfx::Resample16kTo32k(clip);
            }
        }
    }
    return {};
}
} // namespace

void MMOptionalSfx_Init() {
    const auto mmArchives = ComboOptionalSfx::OwnArchives("mm");
#ifdef COMBO_BUILD
    const auto ootArchives = ComboOptionalSfx::OwnArchives("oot");
#else
    const std::shared_ptr<Ship::ArchiveManager> ootArchives;
#endif
    decltype(sMixer)::Bank bank = {
        ComboOptionalSfx::ReadCameraCue(mmArchives, "audio/samples/ZTarget_META"),
        ReadNaviCue(mmArchives, ootArchives, "audio/samples/Navi - Hello!_META"),
        ReadNaviCue(mmArchives, ootArchives, "audio/samples/Navi - Watch Out!_META"),
        ReadNaviCue(mmArchives, ootArchives, "audio/samples/Navi - Look!_META"),
        ReadNaviCue(mmArchives, ootArchives, "audio/samples/Navi - Hey!_META"),
        ReadNaviCue(mmArchives, ootArchives, "audio/samples/Navi - Listen!_META"),
    };
    for (size_t i = 0; i < TradingPostVoice::kTradingPostClips.size(); ++i) {
        bank[FirstTradingPostClip + i] =
            TradingPostVoice::ReadTradingPostClip(mmArchives, TradingPostVoice::kTradingPostClips[i]);
    }
    sMixer.SetBank(std::move(bank));
}

extern "C" void MMTradingPostVoice_Play(MMTradingPostVoiceCue cue) {
    if (static_cast<unsigned>(cue) < MM_TRADING_POST_VOICE_COUNT) {
        sMixer.Play(FirstTradingPostClip + static_cast<size_t>(cue), ShopkeeperSpeech);
    }
}

extern "C" void MMTradingPostVoice_Stop(void) {
    sMixer.Stop(ShopkeeperSpeech);
}

extern "C" bool MMTwilightPrincessTargeting_TryPlayCamera(void) {
    return sMixer.Play(CameraCue, CameraVoice);
}

extern "C" bool MMCompanionAudio_TryPlay(MMMidnaAudioEvent event) {
    if (!MMCompanion_UseNavi()) {
        return MMMidnaAudio_TryPlay(event);
    }
    switch (event) {
        case MM_MIDNA_AUDIO_TARGET_NPC:
            return sMixer.Play(Hello, Speech);
        case MM_MIDNA_AUDIO_TARGET_ENEMY:
            return sMixer.Play(WatchOut, Speech);
        case MM_MIDNA_AUDIO_TARGET_OTHER:
            return sMixer.Play(Look, Speech);
        case MM_MIDNA_AUDIO_CALL:
        case MM_MIDNA_AUDIO_HINT:
            return sMixer.Play(Hey, Speech);
        case MM_MIDNA_AUDIO_TALK:
            return sMixer.Play(Listen, Speech);
        default:
            return false;
    }
}

void MMOptionalSfx_Mix(int16_t* output, size_t frames) {
    if (!MMCompanion_UseNavi()) {
        sMixer.Stop(Speech);
    }
    sMixer.Mix(output, frames, MMMidnaAudioResources::Gain());
}

extern "C" void MMCompanionAudio_Reset(void) {
    sMixer.Stop(Speech);
    MMMidnaAudio_Reset();
}

void MMOptionalSfx_Reset() {
    sMixer.Reset();
}
