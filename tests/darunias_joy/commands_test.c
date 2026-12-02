#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "test_require.h"

typedef uint32_t u32;
typedef uint16_t u16;
typedef uint8_t u8;
typedef int32_t s32;
#include "seqcmd.h"
#include "2s2h/Enhancements/Audio/AudioCollection.h"

enum { SEQ_PLAYER_BGM_MAIN, SEQ_PLAYER_FANFARE, SEQ_PLAYER_SFX, SEQ_PLAYER_BGM_SUB };
enum { NA_BGM_DISABLED = 0xFFFF, SEQ_FLAG_ASYNC = 0x8000, SEQUENCE_TABLE, FONT_TABLE };
static const u16 wideSong = 0x18A2;

static struct {
    bool isWaitingForFonts;
    u32 startAsyncSeqCmd;
    u16 prevSeqId;
    u16 fontId;
} gActiveSeqs[4];
static u8 sStartSeqDisabled;
static u8 sFanfareState;
static u16 sFanfareSeqId;
static unsigned starts;
static u16 lastId, lastArgs, lastFade;
static u8 lastPlayer;
static u32 queued[8];
static size_t queuedCount;
static u8 sSoundModeList[] = { 0 };

#define AUDIOCMD_GLOBAL_SET_SOUND_MODE(mode) ((void)(mode))
#define AUDIOCMD_GLOBAL_DISCARD_SEQ_FONTS(id) ((void)(id))
#define AUDIOCMD_GLOBAL_ASYNC_LOAD_FONT(font, player) ((void)(font), (void)(player))
#define AUDIOCMD_GLOBAL_POP_PERSISTENT_CACHE(table) ((void)(table))

static void AudioSeq_QueueSeqCmd(u32 cmd) {
    REQUIRE(queuedCount < sizeof(queued) / sizeof(*queued));
    queued[queuedCount++] = cmd;
}

static void AudioSeq_StartSequence(u8 player, u16 id, u16 args, u16 fade) {
    ++starts;
    lastPlayer = player;
    lastId = id;
    lastArgs = args;
    lastFade = fade;
}

static s32* AudioThread_GetFontsForSequence(u16 seq, u32* count) {
    static s32 font;
    (void)seq;
    *count = 1;
    return &font;
}

static void AudioSeq_StopSequence(u8 index, u8 fade) {
    (void)index;
    (void)fade;
}

static bool AudioSeq_IsSeqCmdNotQueued(u32 value, u32 mask) {
    (void)value;
    (void)mask;
    return true;
}

static u16 AudioSeq_GetActiveSeqId(u8 player) {
    (void)player;
    return NA_BGM_DISABLED;
}

static void Audio_MuteBgmPlayersForFanfare(void) {
}

bool AudioCollection_IsDaruniasJoySequence(uint16_t id) {
    return id == wideSong;
}

static void ProcessPlay(u32 cmd) {
    const u8 seqPlayerIndex = (cmd & SEQCMD_SEQPLAYER_MASK) >> 24;
    u16 seqId, seqArgs, fadeTimer;
    u32 outNumFonts;
    u8 subOp, val;
    switch (cmd >> 28) {
#include "command_cases.inc"
    }
}

#include "fanfare.inc"

static void CheckFanfare(u16 id) {
    sFanfareSeqId = id;
    sFanfareState = 1;
    queuedCount = 0;
    const unsigned before = starts;
    Audio_UpdateFanfare();
    REQUIRE(queuedCount == 2);
    ProcessPlay(queued[0]);
    REQUIRE(starts == before + 1 && lastPlayer == SEQ_PLAYER_FANFARE && lastId == id);
    REQUIRE(lastArgs == 0 && lastFade == 0);
}

int main(void) {
    SEQCMD_PLAY_CUSTOM_SEQUENCE(SEQ_PLAYER_BGM_MAIN, 3, wideSong);
    ProcessPlay(queued[0]);
    REQUIRE(starts == 1 && lastPlayer == SEQ_PLAYER_BGM_MAIN && lastId == wideSong);
    REQUIRE(lastArgs == 0 && lastFade == 24);

    sStartSeqDisabled = 1;
    ProcessPlay(queued[0]);
    REQUIRE(starts == 1);
    sStartSeqDisabled = 0;
    gActiveSeqs[SEQ_PLAYER_BGM_MAIN].isWaitingForFonts = true;
    ProcessPlay(queued[0]);
    REQUIRE(starts == 1);
    gActiveSeqs[SEQ_PLAYER_BGM_MAIN].isWaitingForFonts = false;

    SEQCMD_PLAY_SEQUENCE(SEQ_PLAYER_BGM_SUB, 10, 0x1A | 0x800 | SEQ_FLAG_ASYNC);
    ProcessPlay(queued[1]);
    REQUIRE(starts == 2 && lastPlayer == SEQ_PLAYER_BGM_SUB && lastId == 0x1A);
    REQUIRE(lastArgs == 0x88 && lastFade == 80);

    CheckFanfare(wideSong);
    CheckFanfare(0x41);
    puts("PASS wide 2Ship previews and fanfares, stock sequence flags and play gates");
}
