#include "audio/OptionalSfxMixer.h"
#include "audio/TradingPostVoiceClips.h"
#include <libultraship/bridge/consolevariablebridge.h>

namespace {
ComboOptionalSfx::Mixer<MM_TRADING_POST_VOICE_COUNT, 1> sVoices;
} // namespace

void SOHTradingPostVoice_Init() {
    const auto archives = ComboOptionalSfx::OwnArchives("oot");
    decltype(sVoices)::Bank clips;
    for (size_t i = 0; i < clips.size(); ++i) {
        clips[i] = TradingPostVoice::ReadTradingPostClip(archives, TradingPostVoice::kTradingPostClips[i]);
    }
    auto& ireneGreeting = clips[MM_TRADING_POST_IRENE_GREETING];
    if (ireneGreeting.empty()) {
        ireneGreeting = TradingPostVoice::ReadTradingPostClip(
            archives, "custom/cor/kokiri_graveyard_passage/Irene/Voice/Greeting.wav");
    }
    sVoices.SetBank(std::move(clips));
}

extern "C" void SOHTradingPostVoice_Play(MMTradingPostVoiceCue cue) {
    if (static_cast<unsigned>(cue) < MM_TRADING_POST_VOICE_COUNT) {
        sVoices.Play(static_cast<size_t>(cue), 0);
    }
}

extern "C" void SOHTradingPostVoice_Stop(void) {
    sVoices.Stop(0);
}

void SOHTradingPostVoice_Mix(int16_t* output, size_t frames) {
    const float master = std::clamp(CVarGetInteger("gSettings.Volume.Master", 40), 0, 100) / 100.0f;
    const float sfx = std::clamp(CVarGetInteger("gSettings.Volume.SFX", 100), 0, 100) / 100.0f;
    sVoices.Mix(output, frames, master * sfx);
}

void SOHTradingPostVoice_Reset() {
    sVoices.Reset();
}
