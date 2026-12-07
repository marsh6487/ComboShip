#ifndef TRADING_POST_VOICE_H
#define TRADING_POST_VOICE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum MMTradingPostVoiceCue {
    MM_TRADING_POST_IRENE_GREETING,
    MM_TRADING_POST_PURAH_GREETING,
    MM_TRADING_POST_PURAH_ASK_CONTINUE,
    MM_TRADING_POST_PURAH_CONTINUE,
    MM_TRADING_POST_PURAH_LEAVE,
    MM_TRADING_POST_VOICE_COUNT,
} MMTradingPostVoiceCue;

void MMTradingPostVoice_Play(MMTradingPostVoiceCue cue);
void MMTradingPostVoice_Stop(void);
void SOHTradingPostVoice_Play(MMTradingPostVoiceCue cue);
void SOHTradingPostVoice_Stop(void);

#ifdef __cplusplus
}
void SOHTradingPostVoice_Init();
void SOHTradingPostVoice_Mix(int16_t* output, size_t frames);
void SOHTradingPostVoice_Reset();
#endif

#endif
