#pragma once

#include "TradingPostVoice.h"
#include "OptionalSfxArchive.h"
#include "Pcm16Wav.h"
#include <array>

namespace TradingPostVoice {
constexpr std::array<const char*, MM_TRADING_POST_VOICE_COUNT> kTradingPostClips = {
    "alt/objects/object_ani/IreneTradingPost/Voice/Greeting.wav",
    "alt/objects/object_fsn/PurahTradingPost/Voice/Greeting.wav",
    "alt/objects/object_fsn/PurahTradingPost/Voice/AskContinue.wav",
    "alt/objects/object_fsn/PurahTradingPost/Voice/Continue.wav",
    "alt/objects/object_fsn/PurahTradingPost/Voice/Leave.wav",
};

inline std::vector<int16_t> ReadTradingPostClip(const std::shared_ptr<Ship::ArchiveManager>& archives,
                                                const char* path) {
    if (!archives || !archives->HasFile(path)) {
        return {};
    }
    const auto file = archives->LoadFile(path);
    if (!file || !file->Buffer) {
        return {};
    }
    const auto& bytes = *file->Buffer;
    return ComboPcm16Wav::Decode({ reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size() });
}

} // namespace TradingPostVoice
