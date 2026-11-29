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
ActorCutscene* CutsceneManager_GetCutsceneEntry(s16 csId) { return NULL; }
void DayTelop_Init(GameState* state) {}
u16 Entrance_CreateFromSpawn(s32 spawn) { return 0; }
u32 Environment_GetStormState(PlayState* play) { return STORM_STATE_OFF; }
void Environment_NewDay(EnvironmentContext* envCtx) {}
void Environment_PlaySceneSequence(PlayState* play) {}
void Environment_PlayStormNatureAmbience(PlayState* play) {}
void Environment_StopStormNatureAmbience(PlayState* play) {}
void Flags_ClearWeekEventReg(s32 flag) {}
void Flags_ClearEventInf(s32 flag) {}
void Flags_SetEventInf(s32 flag) {}
bool GameInteractor_Should(GIVanillaBehavior flag, uint32_t result, ...) { return result; }
void Interface_NewDay(PlayState* play, s32 day) { ++sNewDayCalls; }
void Interface_SetHudVisibility(u16 hudVisibility) {}
void Interface_StartMoonCrash(PlayState* play) { ++sMoonCrashCalls; }
void Message_DisplaySceneTitleCard(PlayState* play, u16 textId) { sLastTitleCard = textId; }
bool Play_InCsMode(PlayState* play) { return false; }
s32 Play_IsDebugCamEnabled(void) { return false; }
void Play_SetRespawnData(PlayState* play, s32 mode, u16 entrance, s32 room, s32 params, Vec3f* pos, s16 yaw) {}
void func_80169EFC(PlayState* play) {}

static void SpawnClock(PlayState* play, EnTest4* clock) {
    clock->actor.csId = CS_ID_NONE;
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
    EnTest4 finalNight = { 0 };

    forestPlay.sceneId = SCENE_LOST_WOODS;
    woodsPlay.sceneId = SCENE_26SARUNOMORI;
    forestPlay.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
    woodsPlay.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;

    gSaveContext.save.day = 1;
    gSaveContext.save.eventDayCount = 1;
    gSaveContext.save.time = CLOCK_TIME(5, 59);
    SpawnClock(&forestPlay, &previous);
    assert(previous.actor.update != NULL);

    // Mirror out of MM and cross back before dawn, without actor overlay teardown.
    MM_ResetFrameLoopForResume();
    assert(CURRENT_DAY == 1 && CURRENT_TIME == CLOCK_TIME(5, 59));
    SpawnClock(&woodsPlay, &arrived);
    assert(arrived.actor.update != NULL);
    SpawnClock(&woodsPlay, &duplicate);
    assert(duplicate.actor.update == NULL);

    gSaveContext.save.time = CLOCK_TIME(6, 0);
    arrived.actor.update(&arrived.actor, &woodsPlay);
    assert(CURRENT_DAY == 2 && gSaveContext.save.eventDayCount == 2);
    assert(sNewDayCalls == 1 && sLastTitleCard == 0x1BB2);
    arrived.actor.update(&arrived.actor, &woodsPlay);
    assert(CURRENT_DAY == 2 && sNewDayCalls == 1);

    // A later handoff should also leave Day 3's moon-crash path available.
    MM_ResetFrameLoopForResume();
    gSaveContext.save.day = 3;
    gSaveContext.save.time = CLOCK_TIME(5, 59);
    SpawnClock(&woodsPlay, &finalNight);
    assert(finalNight.actor.update != NULL);
    gSaveContext.save.time = CLOCK_TIME(6, 0);
    finalNight.actor.update(&finalNight.actor, &woodsPlay);
    assert(sMoonCrashCalls == 1 && finalNight.actor.update == NULL);

    puts("PASS native MM clock after cross-game return, duplicate prevention, Day 2 rollover, and Day 3 moon crash");
    return 0;
}
