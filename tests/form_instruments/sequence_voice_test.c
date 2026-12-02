#include <assert.h>
#include <stdio.h>
#include "global.h"

#if TEST_MM

AudioContext gAudioCtx;
#define AUDIO_CONTEXT gAudioCtx
#define CHANNEL_IO(channel) ((channel).seqScriptIO)
#define SET_INSTRUMENT AudioScript_SetInstrument
#define FONT_INSTRUMENT AudioPlayback_GetInstrumentInner

#else

AudioContext gAudioContext;
AdsrEnvelope gDefaultEnvelope[4];
#define AUDIO_CONTEXT gAudioContext
#define CHANNEL_IO(channel) ((channel).soundScriptIO)
#define SET_INSTRUMENT AudioSeq_SetInstrument
#define FONT_INSTRUMENT Audio_GetInstrumentInner

#endif

static Instrument sStockInstruments[122];
static bool sExtraVoicesAvailable = true;
enum { OCARINA_CHANNEL_INDEX = 13 };

Instrument* FONT_INSTRUMENT(s32 fontId, s32 instId) {
    assert(fontId == 0 || fontId == 1);
    assert(instId >= 0 && instId < ARRAY_COUNT(sStockInstruments));
    if (TEST_MM && !sExtraVoicesAvailable && (instId == 83 || instId == 119)) {
        return NULL;
    }
    return &sStockInstruments[instId];
}

#if TEST_MM
static Sample sSample;
static s8 sOcarinaInstrumentId;
static bool sOcarinaPreviewPlaying;
static u32 sOcarinaInputButtonCur, sOcarinaInputButtonStart;
static u8 sOcarinaDisableTimer, sPlaybackState;
static u8 sLastQueuedInstrument, sConfiguredPlayerInstrument;

#undef SEQCMD_SET_CHANNEL_IO
#define SEQCMD_SET_CHANNEL_IO(player, channel, port, data) sLastQueuedInstrument = (data)
#define SFX_CHANNEL_OCARINA OCARINA_CHANNEL_INDEX

void AudioOcarina_ResetAndMute(void) {
    sPlaybackState = 0;
}

void AudioOcarina_ReadControllerInput(void) {
    sOcarinaInputButtonCur = 1;
}

void Audio_SetSfxVolumeExceptSystemAndOcarinaBanks(u8 volume) {
    assert(volume == 0x40);
}

void AudioSfx_LowerBgmVolume(u8 channel) {
    assert(channel == OCARINA_CHANNEL_INDEX);
}

u8 AudioEditor_GetInstrumentReplacement(u8 instrument) {
    return sConfiguredPlayerInstrument ? sConfiguredPlayerInstrument : instrument;
}

void AudioOcarina_SetPlaybackSong(s8 song, u8 state) {
    assert(song == OCARINA_SONG_EPONAS + 1);
    sPlaybackState = state;
}

#else
static Instrument sDonorInstruments[3];

Instrument* MmGakki_GetOcarinaInstrument(u8 id) {
    if (sExtraVoicesAvailable && id >= OCARINA_INSTRUMENT_GORON_DRUMS && id <= OCARINA_INSTRUMENT_DEKU_PIPES) {
        return &sDonorInstruments[id - OCARINA_INSTRUMENT_GORON_DRUMS];
    }
    return NULL;
}
#endif

#include "production_sequence.inc"

#if TEST_MM
static void TestPlayerSelection(void) {
    AudioOcarina_SetPlayerInstrument(OCARINA_INSTRUMENT_GORON_DRUMS);
    assert(sLastQueuedInstrument == OCARINA_INSTRUMENT_GORON_DRUMS);
    assert(AudioOcarina_GetFanfareInstrument(53) == 92);

    sConfiguredPlayerInstrument = OCARINA_INSTRUMENT_GRIND_ORGAN;
    AudioOcarina_SetPlayerInstrument(OCARINA_INSTRUMENT_GORON_DRUMS);
    assert(sLastQueuedInstrument == OCARINA_INSTRUMENT_GRIND_ORGAN);
    assert(AudioOcarina_GetFanfareInstrument(92) == 83);

    // An NPC uses the instrument named by its script.
    AudioOcarina_SetInstrument(OCARINA_INSTRUMENT_ZORA_GUITAR);
    assert(sLastQueuedInstrument == OCARINA_INSTRUMENT_ZORA_GUITAR);
    AudioOcarina_PlayInstrumentPreview(OCARINA_INSTRUMENT_FLUTE);
    assert(AudioOcarina_GetPreviewInstrument() == OCARINA_INSTRUMENT_OFF);

    AudioOcarina_SetInstrument(OCARINA_INSTRUMENT_OFF);
    sOcarinaDisableTimer = 12;
    AudioOcarina_PlayInstrumentPreview(OCARINA_INSTRUMENT_FLUTE);
    assert(sLastQueuedInstrument == OCARINA_INSTRUMENT_FLUTE);
    assert(AudioOcarina_GetPreviewInstrument() == OCARINA_INSTRUMENT_FLUTE);
    assert(sOcarinaDisableTimer == 0 && sPlaybackState == 1);
    assert(AudioOcarina_GetFanfareInstrument(92) == 119);

    AudioOcarina_SetPlayerInstrument(OCARINA_INSTRUMENT_DEFAULT);
    assert(sLastQueuedInstrument == OCARINA_INSTRUMENT_GRIND_ORGAN && sPlaybackState == 0);
    assert(AudioOcarina_GetPreviewInstrument() == OCARINA_INSTRUMENT_OFF);
    AudioOcarina_SetInstrument(OCARINA_INSTRUMENT_OFF);
    AudioOcarina_PlayInstrumentPreview(OCARINA_INSTRUMENT_HARP);
    AudioOcarina_StopInstrumentPreview();
    assert(sLastQueuedInstrument == OCARINA_INSTRUMENT_OFF && sPlaybackState == 0);
    puts("PASS MM per-form voice selection, exact preview, script bypass and fanfare lead");
}
#endif

int main(void) {
    SequencePlayer* sfx = &AUDIO_CONTEXT.seqPlayers[SEQ_PLAYER_SFX];
    SequenceChannel ocarina = { .seqPlayer = sfx };
    SequenceChannel other = { .seqPlayer = sfx };
    sfx->seqId = NA_BGM_GENERAL_SFX;
    sfx->channels[OCARINA_CHANNEL_INDEX] = &ocarina;
    CHANNEL_IO(ocarina)[4] = NA_SE_OC_OCARINA & 0xFF;
    CHANNEL_IO(other)[4] = NA_SE_OC_OCARINA & 0xFF;

#if TEST_MM
    sfx->playerIndex = SEQ_PLAYER_SFX;
    ocarina.channelIndex = OCARINA_CHANNEL_INDEX;
    sStockInstruments[83].normalPitchTunedSample.sample = &sSample;
    sStockInstruments[119].normalPitchTunedSample.sample = &sSample;
    const u8 ids[] = { OCARINA_INSTRUMENT_GRIND_ORGAN, OCARINA_INSTRUMENT_FLUTE };
    const u8 scriptSlots[] = { 52, 85 };
    Instrument* expected[] = { &sStockInstruments[83], &sStockInstruments[119] };
    const u8 unavailableSlots[] = { 52, 52 };
#else
    const u8 ids[] = { OCARINA_INSTRUMENT_GORON_DRUMS, OCARINA_INSTRUMENT_ZORA_GUITAR, OCARINA_INSTRUMENT_DEKU_PIPES };
    const u8 scriptSlots[] = { 52, 85, 86 };
    Instrument* expected[] = { &sDonorInstruments[0], &sDonorInstruments[1], &sDonorInstruments[2] };
    const u8 unavailableSlots[] = { 52, 85, 86 };
#endif

    // These inputs are the native seq-0 table results when it masks each
    // extended voice ID. Only the playing ocarina channel can reinterpret them.
    for (size_t i = 0; i < ARRAY_COUNT(ids); i++) {
        CHANNEL_IO(ocarina)[7] = ids[i] - 1;
        SET_INSTRUMENT(&ocarina, scriptSlots[i]);
        assert(ocarina.hasInstrument && ocarina.instrument == expected[i]);

        CHANNEL_IO(other)[7] = ids[i] - 1;
        SET_INSTRUMENT(&other, scriptSlots[i]);
        assert(other.instrument == &sStockInstruments[scriptSlots[i]]);

        CHANNEL_IO(ocarina)[4] = -1;
        SET_INSTRUMENT(&ocarina, scriptSlots[i]);
        assert(ocarina.instrument == &sStockInstruments[scriptSlots[i]]);
        CHANNEL_IO(ocarina)[4] = NA_SE_OC_OCARINA & 0xFF;

        sfx->seqId = 1;
        SET_INSTRUMENT(&ocarina, scriptSlots[i]);
        assert(ocarina.instrument == &sStockInstruments[scriptSlots[i]]);
        sfx->seqId = NA_BGM_GENERAL_SFX;

        sExtraVoicesAvailable = false;
        SET_INSTRUMENT(&ocarina, scriptSlots[i]);
        assert(ocarina.instrument == &sStockInstruments[unavailableSlots[i]]);
        sExtraVoicesAvailable = true;
    }

    // Real native IDs continue to use the sequence's own table.
    CHANNEL_IO(ocarina)[7] = 0;
    SET_INSTRUMENT(&ocarina, 52);
    assert(ocarina.instrument == &sStockInstruments[52]);
    puts("PASS native ocarina sequence routes the selected voice and isolates unrelated channels");
#if TEST_MM
    TestPlayerSelection();
#endif
    return 0;
}
