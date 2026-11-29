#include "2s2h/GameInteractor/GameInteractor.h"
#include "overlays/actors/ovl_En_Test4/z_en_test4.h"
#include "overlays/gamestates/ovl_daytelop/z_daytelop.h"
#include "z64horse.h"

#include <assert.h>
#include <stdio.h>

extern ActorProfile En_Test4_Profile;
void MM_ResetFrameLoopForResume(void);

SaveContext gSaveContext;
s32 gHorseIsMounted;
u8 gWeatherMode;
u8 gSceneSeqState;
u16 gSkyboxNumStars;
static int sNewDayCalls;
static int sMoonCrashCalls;
static int sSceneReloads;
static u16 sLastTitleCard;

void Actor_Kill(Actor* actor) {
    actor->update = NULL;
    actor->draw = NULL;
}

void Audio_PlaySfx(u16 sfxId) {}
void Audio_PlaySfx_2(u16 sfxId) {}
void Audio_PlaySfx_BigBells(Vec3f* pos, u8 volumeIndex) {}
void CutsceneManager_Queue(s16 csId) {}
s16 CutsceneManager_IsNext(s16 csId) { return false; }
s16 CutsceneManager_Start(s16 csId, Actor* actor) { return csId; }
s16 CutsceneManager_Stop(s16 csId) { return csId; }
ActorCutscene* CutsceneManager_GetCutsceneEntry(s16 csId) {
    static ActorCutscene dawnCutscene = { .additionalCsId = 12 };
    assert(csId == 11);
    return &dawnCutscene;
}
void DayTelop_Init(GameState* state) {}
u16 Entrance_CreateFromSpawn(s32 spawn) { return 0; }
u32 Environment_GetStormState(PlayState* play) { return STORM_STATE_OFF; }
void Environment_NewDay(EnvironmentContext* envCtx) {}
void Environment_PlaySceneSequence(PlayState* play) {}
void Environment_PlayStormNatureAmbience(PlayState* play) {}
void Environment_StopStormNatureAmbience(PlayState* play) {}
void Flags_ClearWeekEventReg(s32 flag) {}
void Flags_ClearEventInf(s32 flag) { gSaveContext.eventInf[flag >> 4] &= ~(1 << (flag & 0xF)); }
void Flags_SetEventInf(s32 flag) { gSaveContext.eventInf[flag >> 4] |= 1 << (flag & 0xF); }
bool GameInteractor_Should(GIVanillaBehavior flag, uint32_t result, ...) { return result; }
void Interface_NewDay(PlayState* play, s32 day) { ++sNewDayCalls; }
void Interface_SetHudVisibility(u16 hudVisibility) {}
void Interface_StartMoonCrash(PlayState* play) { ++sMoonCrashCalls; }
void Message_DisplaySceneTitleCard(PlayState* play, u16 textId) { sLastTitleCard = textId; }
bool Play_InCsMode(PlayState* play) { return false; }
s32 Play_IsDebugCamEnabled(void) { return false; }
void Play_SetRespawnData(PlayState* play, s32 mode, u16 entrance, s32 room, s32 params, Vec3f* pos, s16 yaw) {}
void func_80169EFC(PlayState* play) { ++sSceneReloads; }

static void SpawnClock(PlayState* play, EnTest4* clock, s8 csId) {
    clock->actor.csId = csId;
    clock->actor.update = En_Test4_Profile.update;
    En_Test4_Profile.init(&clock->actor, play);
}

int main(void) {
    static PlayState forestPlay;
    static PlayState woodsPlay;
    Player player = { 0 };
    EnTest4 previous = { 0 };
    EnTest4 arrived = { 0 };
    EnTest4 duplicate = { 0 };
    EnTest4 inPlaceDawn = { 0 };
    EnTest4 finalNight = { 0 };

    forestPlay.sceneId = SCENE_LOST_WOODS;
    woodsPlay.sceneId = SCENE_26SARUNOMORI;
    forestPlay.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
    woodsPlay.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;

    gSaveContext.save.day = 1;
    gSaveContext.save.eventDayCount = 1;
    gSaveContext.save.time = CLOCK_TIME(5, 59);
    SpawnClock(&forestPlay, &previous, CS_ID_NONE);
    assert(previous.actor.update != NULL);

    // Mirror out of MM and cross back before dawn, without actor overlay teardown.
    MM_ResetFrameLoopForResume();
    assert(CURRENT_DAY == 1 && CURRENT_TIME == CLOCK_TIME(5, 59));
    // Woods of Mystery room 1's authored En_Test4 actor uses cutscene ID 11.
    SpawnClock(&woodsPlay, &arrived, 11);
    assert(arrived.actor.update != NULL);
    SpawnClock(&woodsPlay, &duplicate, 11);
    assert(duplicate.actor.update == NULL);

    gSaveContext.save.time = CLOCK_TIME(6, 0);
    arrived.actor.update(&arrived.actor, &woodsPlay);
    assert(!arrived.actor.update && sSceneReloads == 1);
    assert(gSaveContext.respawnFlag == -4 && CHECK_EVENTINF(EVENTINF_TRIGGER_DAYTELOP));
    assert(CURRENT_DAY == 1); // DayTelop increments the saved day when it starts.

    // Areas with no authored dawn cutscene instead advance the day in place.
    MM_ResetFrameLoopForResume();
    gSaveContext.respawnFlag = 0;
    player.stateFlags1 = 0;
    CLEAR_EVENTINF(EVENTINF_TRIGGER_DAYTELOP);
    gSaveContext.save.time = CLOCK_TIME(5, 59);
    SpawnClock(&forestPlay, &inPlaceDawn, CS_ID_NONE);
    assert(inPlaceDawn.actor.update != NULL);
    gSaveContext.save.time = CLOCK_TIME(6, 0);
    inPlaceDawn.actor.update(&inPlaceDawn.actor, &forestPlay);
    assert(CURRENT_DAY == 2 && gSaveContext.save.eventDayCount == 2);
    assert(sNewDayCalls == 1 && sLastTitleCard == 0x1BB2);
    inPlaceDawn.actor.update(&inPlaceDawn.actor, &forestPlay);
    assert(CURRENT_DAY == 2 && sNewDayCalls == 1);

    // A later handoff should also leave Day 3's moon-crash path available.
    MM_ResetFrameLoopForResume();
    gSaveContext.save.day = 3;
    gSaveContext.save.time = CLOCK_TIME(5, 59);
    SpawnClock(&woodsPlay, &finalNight, 11);
    assert(finalNight.actor.update != NULL);
    gSaveContext.save.time = CLOCK_TIME(6, 0);
    finalNight.actor.update(&finalNight.actor, &woodsPlay);
    assert(sMoonCrashCalls == 1 && finalNight.actor.update == NULL);

    puts("PASS native MM clock after cross-game return, Woods of Mystery DayTelop, in-place dawn, and moon crash");
    return 0;
}
