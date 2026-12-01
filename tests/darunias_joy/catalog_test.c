#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/DaruniasJoy.h"
#include "test_require.h"

#if TEST_MM
#define PR_OS_VOICE_H
#define PR_OS_MESSAGE_H
typedef void* OSMesg;
typedef struct { int unused; } OSMesgQueue, OSIoMesg, OSTask, OSPiHandle, Acmd;
#include "z64audio.h"
#include "2s2h/Enhancements/Audio/AudioCollection.h"
#define LOAD_CONTEXT gAudioCtx
#define SEQUENCE_MAP gSequenceMap
#define SEQUENCE_MAP_SIZE gSequenceMapSize
#define FONT_MAP gFontMap
#define FONT_MAP_SIZE gFontMapSize
#define HANDLE_FLOW AudioScript_HandleScriptFlowControl
#define PROCESS_SCRIPT_END (-1)
#else
#include "audio_engine_types.h"
#include "soh/Enhancements/audio/AudioCollection.h"
#define LOAD_CONTEXT gAudioContext
#define SEQUENCE_MAP sequenceMap
#define SEQUENCE_MAP_SIZE sequenceMapSize
#define FONT_MAP fontMap
#define FONT_MAP_SIZE fontMapSize
#define HANDLE_FLOW AudioSeq_HandleScriptFlowControl
#define MM_SEQ_CAP_HEADROOM 256
#define MM_FONT_CAP_HEADROOM 64
static size_t sSequenceMapCapacity;
static size_t sFontMapCapacity;
#endif

#include "audio/CustomSequenceIds.h"

#define ARRAY_COUNT(array) (sizeof(array) / sizeof((array)[0]))

typedef struct {
    const char* path;
    SequenceData sequence;
    SoundFont font;
    int sourceFont;
} Resource;

#include "catalog.inc"

AudioContext LOAD_CONTEXT;
char** SEQUENCE_MAP;
char** FONT_MAP;
size_t SEQUENCE_MAP_SIZE;
size_t FONT_MAP_SIZE;
static u8 seqCachePolicyMap[MAX_AUTHENTIC_SEQID];
static bool occupied[UINT16_MAX + 1];
static size_t normalCount, packCount, fanfareCount;

bool AudioCollection_HasSequenceNum(uint16_t id) {
    return occupied[id];
}

void AudioCollection_AddToCollection(char* path, uint16_t id) {
    REQUIRE(id != UINT16_MAX && !occupied[id]);
    occupied[id] = true;
    if (DaruniasJoy_IsTrack(path)) {
        REQUIRE(normalCount == LEGACY_COUNT);
        REQUIRE(!TEST_MM || id != 0x7FF);
        ++packCount;
        fanfareCount += strcmp(strrchr(path, '_'), "_fanfare") == 0;
        return;
    }

    // The built-in songs must not move existing custom picks even when the
    // archive manager lists the built-in pack first.
    REQUIRE(packCount == 0 && normalCount < LEGACY_COUNT);
    REQUIRE(id == FIRST_CUSTOM_ID + normalCount);
    const char legacyPrefix[] = "custom/music/zzz-legacy-";
    REQUIRE(strncmp(path, legacyPrefix, sizeof(legacyPrefix) - 1) == 0);
    REQUIRE(strtoul(path + sizeof(legacyPrefix) - 1, NULL, 10) == normalCount);
    ++normalCount;
}

static Resource* FindResource(const char* path) {
    for (size_t i = 0; i < ARRAY_COUNT(resources); ++i) {
        if (strcmp(resources[i].path, path) == 0) {
            return &resources[i];
        }
    }
    fprintf(stderr, "Missing fixture resource: %s\n", path);
    abort();
}

static char** ResourceMgr_ListFiles(const char* mask, int* count) {
    const size_t prefix = strcspn(mask, "*");
    char** list = malloc(ARRAY_COUNT(resources) * sizeof(*list));
    REQUIRE(list != NULL);
    *count = 0;
    for (size_t i = ARRAY_COUNT(resources); i > 0; --i) {
        const char* path = resources[i - 1].path;
        if (strncmp(path, mask, prefix) == 0) {
            list[(*count)++] = strdup(path);
        }
    }
    return list;
}

static SequenceData ResourceMgr_LoadSeqByName(const char* path) {
    return FindResource(path)->sequence;
}

static SequenceData* ResourceMgr_LoadSeqPtrByName(const char* path) {
    return &FindResource(path)->sequence;
}

static SoundFont* ResourceMgr_LoadAudioSoundFontByName(const char* path) {
    return &FindResource(path)->font;
}

static const char* ResourceGetNameByCrc(uint64_t hash) {
    REQUIRE(hash == 0x2A);
    return "custom/fonts/legacy-font";
}

#define LUSLOG_ERROR(...) do { fprintf(stderr, __VA_ARGS__); abort(); } while (0)
#define LUSLOG_DEBUG(...) ((void)0)
#define Messagebox_ShowErrorBox(...) abort()

static void LoadCatalog(void) {
#include "boot_loader.inc"
}

#include "flow.inc"

static void CheckFlow(void) {
    u8 bytes[] = { 0xFC, 0xF7, 0xFF, 0x82, 0x10 };
    SequencePlayer player = { .seqData = bytes };
    SeqScriptState state = { .pc = bytes + 1 };
    REQUIRE(HANDLE_FLOW(&player, &state, 0xF7, 0) == 0);
    REQUIRE(HANDLE_FLOW(&player, &state, 0xF6, 0) == 0);
    REQUIRE(state.depth == 0 && state.pc == bytes + 1);
    REQUIRE(HANDLE_FLOW(&player, &state, 0xF8, 2) == 0);
    state.pc = bytes + 2;
    REQUIRE(HANDLE_FLOW(&player, &state, 0xF7, 0) == 0);
    REQUIRE(state.depth == 1 && state.pc == bytes + 1 && state.remLoopIters[0] == 1);
    state.pc = bytes + 2;
    REQUIRE(HANDLE_FLOW(&player, &state, 0xF7, 0) == 0);
    REQUIRE(state.depth == 0 && state.pc == bytes + 2);

    for (size_t i = 0; i < ARRAY_COUNT(state.stack); ++i) {
        REQUIRE(HANDLE_FLOW(&player, &state, 0xFC, 1) == 0);
    }
    SeqScriptState full = state;
    REQUIRE(HANDLE_FLOW(&player, &state, 0xFC, 0) == -1);
    REQUIRE(HANDLE_FLOW(&player, &state, 0xF8, 2) == -1);
    REQUIRE(state.depth == full.depth && state.pc == full.pc);
    REQUIRE(memcmp(state.stack, full.stack, sizeof(state.stack)) == 0);
    REQUIRE(memcmp(state.remLoopIters, full.remLoopIters, sizeof(state.remLoopIters)) == 0);
    for (size_t i = 0; i < ARRAY_COUNT(state.stack); ++i) {
        REQUIRE(HANDLE_FLOW(&player, &state, 0xFF, 0) == 0);
    }
    REQUIRE(state.depth == 0 && state.pc == bytes + 2);
    REQUIRE(HANDLE_FLOW(&player, &state, 0xFF, 0) == -1);

    state.pc = bytes + 3;
    REQUIRE(HANDLE_FLOW(&player, &state, 0xFD, 0) == 0x210);
    REQUIRE(state.pc == bytes + sizeof(bytes));
}

int main(void) {
    for (size_t id = 0; id < FIRST_CUSTOM_ID; ++id) {
        occupied[id] = true;
    }
    for (size_t id = 2000; id < 2025; ++id) {
        occupied[id] = true;
    }
    LoadCatalog();
    REQUIRE(normalCount == LEGACY_COUNT && packCount == PACK_COUNT && fanfareCount == FANFARE_COUNT);

    size_t verified = 0, lastId = 0;
    for (size_t id = 0; id < SEQUENCE_MAP_SIZE; ++id) {
        if (SEQUENCE_MAP[id] == NULL) {
            continue;
        }
        const Resource* track = FindResource(SEQUENCE_MAP[id]);
        if (DaruniasJoy_IsTrack(track->path)) {
            const int slot = AudioSequence_GetFont(&track->sequence, 0);
            REQUIRE(track->sequence.seqNumber == id && track->sequence.numFonts == 1);
            REQUIRE(slot >= 0 && (size_t)slot < FONT_MAP_SIZE && FONT_MAP[slot] != NULL);
            REQUIRE(FindResource(FONT_MAP[slot])->sourceFont == track->sourceFont);
#if TEST_MM
            REQUIRE(DaruniasJoy_IsOotFont(FONT_MAP[slot]));
#else
            REQUIRE(strncmp(FONT_MAP[slot], "audio/fonts/", sizeof("audio/fonts/") - 1) == 0);
#endif
            ++verified;
            lastId = id;
        } else if (strcmp(track->path, "custom/music/zzz-legacy-000_bgm") == 0) {
            const int slot = AudioSequence_GetFont(&track->sequence, 0);
            REQUIRE(slot >= 0 && (size_t)slot < FONT_MAP_SIZE && FONT_MAP[slot] != NULL);
            REQUIRE(strcmp(FONT_MAP[slot], "custom/fonts/legacy-font") == 0);
        }
        free(SEQUENCE_MAP[id]);
    }
    REQUIRE(verified == PACK_COUNT && lastId > 0x7FF);
    REQUIRE(AudioCollection_NextCustomSequenceId(0xFFFF, -1) == 0xFFFF);
    for (size_t id = 0; id < FONT_MAP_SIZE; ++id) {
        free(FONT_MAP[id]);
    }
    free(SEQUENCE_MAP);
    free(FONT_MAP);
    free(LOAD_CONTEXT.seqLoadStatus);
    free(LOAD_CONTEXT.fontLoadStatus);

    CheckFlow();
    printf("PASS %s catalog, existing custom ID order, OoT font routing and script stack guards\n",
           TEST_MM ? "2Ship" : "SoH");
}
