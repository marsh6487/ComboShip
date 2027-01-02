// The breaks caught here are a variant entering vanilla story/init branches,
// losing room/position at the native cutscene end, or equipping an unowned sword.
#include "time_pedestal_fixture.h"
#include "test_require.h"
#include <cstdio>
#include <cstdarg>
#include <vector>

std::map<u32, Gfx*> fixturePakEquipment;
const char* fixtureForcedForm = nullptr;
static int skipStorySetting;
static bool pakActive, altActive, replaceHandHook, invisibleLink;
static Gfx nativeSword, altSword, pakSword, pakHandSword, emptyHand, wrongSword;
static const void* drawnSword;
static bool customMasterAsset, altAssetsSetting = true;
static Gfx customSwordCommands[5], customHandSword;
static Gfx& customMasterSword = customSwordCommands[0];
static size_t customSwordSize;
static Vec3f plantedTranslation;
static bool bladeTurned;
static int normalSwordEquipCalls, startModeHookCalls;
static int cutsceneAudioFlag;
static int postSwordDrawCalls, fireSwordDrawCalls;
static const Gfx* capturedFireSwordHand;
static int cameraCreates, cameraCopies, cameraClears, letterboxSize;
static bool failSubCamera;
static float restingSwordRotation;
static float rootMovementYScale;
static LinkAnimationHeader idleAnimation, childArrivalAnimation, adultArrivalAnimation, departureAnimation;
static std::vector<Collider*> registeredColliders;

extern "C" {
void AnimationContext_SetMoveActor(PlayState*, Actor*, SkelAnime*, f32 yScale) {
    rootMovementYScale = yScale;
}
SaveContext gSaveContext;
PlayState* gPlayState;
bool fixtureRando;
FixtureExtendedEquipment gExtEquipState;
static FixtureNeiSave neiSave;
FixtureNeiSave* Nei_Save(void) {
    return &neiSave;
}
void ExtEquip_CleanupSlot(s16, u8) {
}
void ExtEquip_ReloadBIcon(void) {
}
void ExtEquip_RefreshPlayer(void) {
}
s32 CVarGetInteger(const char* name, s32 fallback) {
    if (strcmp(name, CVAR_ENHANCEMENT("TimeSavers.SkipCutscene.Story")) == 0 && skipStorySetting >= 0)
        return skipStorySetting;
    if (strcmp(name, CVAR_SETTING("AltAssets")) == 0)
        return altAssetsSetting;
    return fallback;
}
const char gLinkChildLeftHandHoldingMasterSwordDL[] =
    "__OTR__objects/object_link_child/gLinkChildLeftHandHoldingMasterSwordDL";
const char object_toki_objects_DL_001BD0[] = "__OTR__objects/object_toki_objects/object_toki_objects_DL_001BD0";
void Fixture_RecordDraw(const void* dl) {
    drawnSword = dl;
}
static int firePedestalDraws;
void DinFireSword_DrawPedestal(PlayState*) {
    ++firePedestalDraws;
}

void DinFireSword_DrawHand(PlayState* play, Player* player, void* selectedHand) {
    REQUIRE(player == GET_PLAYER(play) && selectedHand != nullptr);
    ++fireSwordDrawCalls;
    capturedFireSwordHand = static_cast<const Gfx*>(selectedHand);
}

void* DinFireSword_HandDL(PlayState*, Player*, void*, u8, u8, u8) {
    return nullptr; // This fixture uses the ordinary ceremonial sword assets.
}

void Player_ApplyLanternGrip(Player*, s32, Gfx**) {
    // No lantern in these cases; its grip is covered by tests/nei_lantern_grip.
}

void BossRemains_DrawOdolwaSword(PlayState*, Player*) {
    postSwordDrawCalls++;
}
void Matrix_Push(void) {
    plantedTranslation = {};
    bladeTurned = false;
}
void Matrix_Pop(void) {
}
void Matrix_Translate(f32 x, f32 y, f32 z, u8) {
    if (bladeTurned) {
        plantedTranslation = { x, y, z };
    }
}
void Matrix_Scale(f32, f32, f32, u8) {
}
void Matrix_RotateZ(f32 angle, u8) {
    restingSwordRotation = angle;
    bladeTurned = true;
}
f32 BgCheck_EntityRaycastFloor5(PlayState*, void*, void** poly, s32* bgId, Actor* actor, Vec3f* point) {
    REQUIRE(point->x == actor->world.pos.x && point->z == actor->world.pos.z);
    REQUIRE(point->y > -56.0f && point->y < 100.0f);
    *poly = actor;
    *bgId = 0;
    return -56.0f; // Authored room-10 stump; its actor anchor is seven units lower.
}
s16 Play_CreateSubCamera(PlayState* play) {
    cameraCreates++;
    if (failSubCamera)
        return SUBCAM_NONE;
    REQUIRE(!play->subCameraAllocated);
    play->subCameraAllocated = true;
    play->subCamera.uid = 42;
    return 1;
}
s16 Play_GetActiveCamId(PlayState* play) {
    return play->activeCamera;
}
Camera* Play_GetCamera(PlayState* play, s16 id) {
    REQUIRE(id == CAM_ID_MAIN || id == 1);
    return id == CAM_ID_MAIN ? &play->camera : play->subCameraAllocated ? &play->subCamera : nullptr;
}
s16 Play_CameraGetUID(PlayState* play, s16 id) {
    Camera* camera = Play_GetCamera(play, id);
    return camera != nullptr ? camera->uid : -1;
}
s16 Play_ChangeCameraStatus(PlayState* play, s16 id, s16 status) {
    Camera* camera = Play_GetCamera(play, id);
    REQUIRE(camera != nullptr);
    camera->status = status;
    if (status == CAM_STAT_ACTIVE)
        play->activeCamera = id;
    return status;
}
void Play_ClearCamera(PlayState* play, s16 id) {
    REQUIRE(id == 1 && play->subCameraAllocated);
    cameraClears++;
    play->subCameraAllocated = false;
}
s32 func_800C0808(PlayState* play, s16 id, Player* player, s16 setting) {
    REQUIRE(player == GET_PLAYER(play));
    Play_GetCamera(play, id)->setting = setting;
    return setting;
}
s32 Play_CameraSetAtEye(PlayState* play, s16 id, Vec3f* at, Vec3f* eye) {
    Play_GetCamera(play, id)->at = *at;
    Play_GetCamera(play, id)->eye = *eye;
    return 3;
}
s32 Play_CameraSetFov(PlayState* play, s16 id, f32 fov) {
    Play_GetCamera(play, id)->fov = fov;
    return 1;
}
void Play_CopyCamera(PlayState* play, s16 to, s16 from) {
    cameraCopies++;
    Camera* dst = Play_GetCamera(play, to);
    Camera* src = Play_GetCamera(play, from);
    dst->at = src->at;
    dst->eye = src->eye;
    dst->fov = src->fov;
}
void Letterbox_SetSizeTarget(s32 size) {
    letterboxSize = size;
}
Gfx* PakLoader_GetTimePedestalSwordDL(void) {
    auto it = fixturePakEquipment.find(0x5450);
    return pakActive && it != fixturePakEquipment.end() && it->second != PAK_DL_STUB ? it->second : nullptr;
}
Gfx* PakLoader_GetTimePedestalHandDL(void) {
    return pakActive ? &emptyHand : nullptr;
}
const char gCustomMasterSwordDL[] = "__OTR__objects/object_custom_equip/gCustomMasterSwordDL";
const char gLinkChildLeftFistNearDL[] = "__OTR__objects/object_link_child/gLinkChildLeftFistNearDL";
const char gLinkAdultLeftHandClosedNearDL[] = "__OTR__objects/object_link_boy/gLinkAdultLeftHandClosedNearDL";
const char gLinkAdultLeftHandHoldingMasterSwordNearDL[] =
    "__OTR__objects/object_link_boy/gLinkAdultLeftHandHoldingMasterSwordNearDL";
const char gLinkAdultLeftHandHoldingMasterSwordFarDL[] =
    "__OTR__objects/object_link_boy/gLinkAdultLeftHandHoldingMasterSwordFarDL";
u8 ResourceMgr_FileAltExists(const char* path) {
    return customMasterAsset && strcmp(path, gCustomMasterSwordDL) == 0;
}
u8 ResourceGetIsCustomByName(const char*) {
    return false;
}
size_t ResourceGetSizeByName(const char* path) {
    REQUIRE(strcmp(path, gCustomMasterSwordDL) == 0);
    return customSwordSize;
}
u8 TransformMasks_IsTransformedAny(void) {
    return false;
}
Gfx* ResourceMgr_LoadGfxByName(const char* path) {
    if (strcmp(path, gCustomMasterSwordDL) == 0)
        return &customMasterSword;
    REQUIRE(strcmp(path, LINK_IS_ADULT ? gLinkAdultLeftHandClosedNearDL : gLinkChildLeftFistNearDL) == 0);
    return &emptyHand;
}
void Fixture_BuildHandItemDL(PlayState*, Gfx** dl, Gfx* hand, Gfx* sword, bool scale) {
    REQUIRE(hand == &emptyHand && (sword == &customMasterSword || sword == &pakSword) && !scale);
    *dl = sword == &pakSword ? &pakHandSword : &customHandSword;
}
Gfx* gPlayerLeftHandBgsDLs[] = { &wrongSword, &nativeSword, &wrongSword, &nativeSword };
Gfx* gPlayerLeftHandClosedDLs[] = { &emptyHand, &emptyHand, &emptyHand, &emptyHand };
Gfx* sPlayerRightHandClosedDLs[] = { &emptyHand, &emptyHand, &emptyHand, &emptyHand };
// These pedestal cases never hold the Switch Hook. Its real hand dispatch is
// exercised independently by tests/nei_held/run_articulated_tests.py.
bool NeiArticulated_UsesSwitchHook(const Player* player) {
    REQUIRE(player->heldItemId != ITEM_SWITCH_HOOK);
    return false;
}
bool NeiArticulated_ApplySwitchHookHand(PlayState*, Player*, Gfx**, Gfx*) {
    REQUIRE(false); // An unrelated item must not take ownership of the sword hand.
    return false;
}
Gfx* Player_ResolveLimbDLForDummyOrLocal(void* path) {
    if (path == &emptyHand)
        return &emptyHand;
    REQUIRE(strcmp(static_cast<const char*>(path), LINK_IS_ADULT ? gLinkAdultLeftHandHoldingMasterSwordNearDL
                                                                 : gLinkChildLeftHandHoldingMasterSwordDL) == 0);
    return altActive ? &altSword : &nativeSword;
}
u8 PakLoader_HasActiveModel(void) {
    return pakActive;
}
bool GameInteractor_InvisibleLinkActive(void) {
    return invisibleLink;
}
s32 LinkAnimation_Update(PlayState* play, SkelAnime* skel) {
    // Other cue tests set the requested frame directly.
    if (skel->animation == &childArrivalAnimation || skel->animation == &adultArrivalAnimation ||
        skel->animation == &departureAnimation) {
        return LinkAnimation_Once(play, skel);
    }
    return false;
}
void LinkAnimation_Change(PlayState*, SkelAnime* skel, LinkAnimationHeader* anim, f32 speed, f32 start, f32 end, u8,
                          f32) {
    skel->animation = anim;
    skel->curFrame = start;
    skel->endFrame = end;
    skel->playSpeed = speed;
    skel->animLength = anim == &childArrivalAnimation ? 51 : 80;
}
void Player_Action_Idle(Player*, PlayState*) {
}
s32 Player_UpdateUpperBody(Player*, PlayState*) {
    return false;
}
s32 func_8008F128(Player*) {
    return false;
}
void Player_Action_8084E604(Player*, PlayState*) {
}
void Player_UpperAction_ChangeHeldItem(Player*, PlayState*) {
}
s32 Fixture_TurnActionHandler(Player*, PlayState*) {
    return false;
}
s32 Player_ActionHandler_2(Player* player, PlayState* play) {
    // The grab action boundary accepts only a fresh A edge. Exercise the real
    // action-list dispatch above it, including its held-item and cutscene guards.
    if (!(play->state.input[0].press.button & BTN_A))
        return false;
    REQUIRE(player->interactRangeActor != nullptr);
    player->interactRangeActor->parent = &player->actor;
    return true;
}
s32 func_80845BA0(PlayState*, Player* player, f32* speed, s32 distance) {
    REQUIRE(*speed == 0.0f && player->linearVelocity == 0.0f && distance == -1);
    return 180; // Stationary dry-land spawn, no door or conveyor.
}
s32 Player_SetupAction(PlayState*, Player* player, PlayerActionFunc action, s32) {
    player->actionFunc = action;
    player->av1.actionVar1 = player->av2.actionVar2 = 0;
    player->stateFlags1 &= ~PLAYER_STATE1_IN_CUTSCENE;
    return true;
}
void func_80846720(PlayState*, Player*, s32) {
    normalSwordEquipCalls++;
}
void Player_AnimPlayOnce(PlayState*, Player* player, LinkAnimationHeader* animation) {
    player->skelAnime.animation = animation;
}
LinkAnimationHeader* Player_GetIdleAnim(Player*) {
    return &idleAnimation;
}
s32 LinkAnimation_OnFrame(SkelAnime* animation, f32 frame) {
    return animation->curFrame == frame;
}
void Player_PlaySfx(Player*, u16) {
}
void Player_PlayVoiceSfx(Player*, u16) {
}
void Player_ProcessAnimSfxList(Player*, AnimSfxEntry*) {
}
u16 gEquipMasks[4] = { 0xF, 0xF0, 0xF00, 0xF000 };
u16 gEquipNegMasks[4] = { 0xFFF0, 0xFF0F, 0xF0FF, 0x0FFF };
u8 gEquipShifts[4] = { 0, 4, 8, 12 };
static int storyWrites, infoWrites, grants, discoveries, offered, rendered;
static bool facing = true;
static u8 savedB;
static u16 playingBgm;
static bool shuffleMasterSword;
void Actor_ProcessInitChain(Actor*, void*) {
}
void CollisionCheck_SetOC(PlayState*, CollisionCheckContext*, Collider* collider) {
    registeredColliders.push_back(collider);
}
void Inventory_ChangeEquipment(s16 type, u16 value) {
    gSaveContext.equips.equipment = (gSaveContext.equips.equipment & gEquipNegMasks[type]) | (value << (type * 4));
}
s32 Flags_GetEventChkInf(s32 flag) {
    return gSaveContext.eventChkInf[flag >> 4] & (1 << (flag & 15));
}
s32 Flags_GetInfTable(s32 flag) {
    return gSaveContext.infTable[flag >> 4] & (1 << (flag & 15));
}
void Flags_SetEventChkInf(s32 flag) {
    storyWrites++;
    gSaveContext.eventChkInf[flag >> 4] |= 1 << (flag & 15);
}
void Flags_SetInfTable(s32 flag) {
    infoWrites++;
    gSaveContext.infTable[flag >> 4] |= 1 << (flag & 15);
}
void Flags_UnsetInfTable(s32 flag) {
    infoWrites++;
    gSaveContext.infTable[flag >> 4] &= ~(1 << (flag & 15));
}
s32 Actor_IsFacingAndNearPlayer(Actor*, f32, s16) {
    return facing;
}
s32 Actor_IsFacingPlayer(Actor*, s16) {
    return facing;
}
s32 Play_InCsMode(PlayState* play) {
    return play->csCtx.state != CS_STATE_IDLE;
}
s32 Actor_HasParent(Actor* actor, PlayState*) {
    return actor->parent != nullptr;
}
s32 Player_GetExplosiveHeld(Player*) {
    return -1;
}
u8 MmForm_IsZoraSwimming(Player*) {
    return false;
}
bool GameInteractor_Should(int flag, bool value, ...) {
    if (flag == VB_EXECUTE_PLAYER_STARTMODE_FUNC)
        startModeHookCalls++;
    if (flag == VB_PLAYER_OVERRIDE_LIMB_DRAW && replaceHandHook) {
        va_list args;
        va_start(args, value);
        int limb = va_arg(args, int);
        auto dl = va_arg(args, Gfx**);
        if (limb == PLAYER_LIMB_L_HAND)
            *dl = &emptyHand;
        va_end(args);
    }
    return value;
}
void Item_Give(PlayState* play, s16 item) {
    Fixture_GiveSword(play, item);
}
u8 Return_Item(u8, int, u8 result) {
    grants++;
    return result;
}
void GameInteractor_ExecuteOnEquipmentDelete(s16, u16) {
}
void TradeItems_SyncWrite(void) {
}
void TradeItems_SyncRead(void) {
}
void Picto_SyncRead(void) {
}
void Bottle_WheelResetTracking(void) {
}
void Entrance_SetEntranceDiscovered(s16, bool) {
    discoveries++;
}
void Audio_QueueSeqCmd(u32 command) {
    playingBgm = command & 0xFFFF;
}
void Audio_PlaySceneSequence(u16 sequence) {
    playingBgm = sequence;
}
void Audio_PlayNatureAmbienceSequence(u8) {
}
void Audio_SetEnvReverb(s8) {
}
s32 Environment_IsForcedSequenceDisabled(void) {
    return 0;
}
void Audio_PlayActorSound2(Actor*, u16) {
}
s32 Flags_GetEnv(PlayState*, s16) {
    return 0;
}
s32 Randomizer_GetSettingValue(s32) {
    return shuffleMasterSword;
}
void Gfx_SetupDL_25Opa(void*) {
    rendered++;
}
void func_8002EBCC(Actor*, PlayState*, s32) {
}
void Math_Vec3f_Copy(Vec3f* dst, Vec3f* src) {
    *dst = *src;
}
f32 Math_SinS(s16 yaw) {
    return sinf(yaw * (3.14159265358979323846f / 32768.0f));
}
f32 Math_CosS(s16 yaw) {
    return cosf(yaw * (3.14159265358979323846f / 32768.0f));
}
void Player_AnimPlayOnceAdjusted(PlayState*, Player*, LinkAnimationHeader*) {
}
void Player_StartAnimMovement(PlayState*, Player*, s32) {
}
void Player_InitItemAction(PlayState*, Player* player, s8 action) {
    player->itemAction = player->heldItemAction = action;
}
s32 Player_ActionToModelGroup(Player*, s32 action) {
    REQUIRE(action == PLAYER_IA_SWORD_CS || action == PLAYER_IA_NONE);
    return action == PLAYER_IA_SWORD_CS ? PLAYER_MODELGROUP_SWORD : PLAYER_MODELGROUP_DEFAULT;
}
void Player_SetEquipmentData(PlayState*, Player*) {
}
s32 Player_SetCsAction(PlayState* play, Actor*, u8 action) {
    play->player.csAction = action;
    return 1;
}
void Audio_SetCutsceneFlag(s32 flag) {
    cutsceneAudioFlag = flag;
}
void func_80068DC0(PlayState*, CutsceneContext* csCtx) {
    csCtx->state = CS_STATE_IDLE;
}
void func_80083108(PlayState* play) {
    Fixture_HudRestore(play);
}
void Play_SaveSceneFlags(PlayState*) {
}
void Save_SaveFile(void) {
    savedB = gSaveContext.equips.buttonItems[0];
}
void Interface_LoadItemIcon1(PlayState*, u16) {
}
void Interface_LoadItemIcon2(PlayState*, u16) {
}
u8 ItemInput_ButtonIsClaimed(u16) {
    return false;
}
u8 Picto_IsOwned(void) {
    return false;
}
u8 Picto_IsOnLensActive(void) {
    return false;
}
u8 PowerKeg_IsOwned(void) {
    return false;
}
u8 PowerKeg_IsOnBombActive(void) {
    return false;
}
void Interface_ChangeHudVisibilityMode(s16) {
}
}
static GameInteractor interactor;
GameInteractor* GameInteractor::Instance = &interactor;
static SaveManager metadataStore;
SaveManager* SaveManager::Instance = &metadataStore;

static void Reset(PlayState& play, BgTokiSwd& sword, bool adult = false, bool rando = false, s16 params = 0x4C57) {
    play = {};
    sword = {};
    gSaveContext = {};
    interactor.hooks.clear();
    gExtEquipState = {};
    neiSave = {};
    metadataStore.data.clear();
    shuffleMasterSword = true;
    skipStorySetting = 0;
    pakActive = altActive = replaceHandHook = invisibleLink = false;
    customMasterAsset = false;
    customSwordSize = 0;
    altAssetsSetting = true;
    normalSwordEquipCalls = startModeHookCalls = 0;
    cutsceneAudioFlag = 0;
    postSwordDrawCalls = fireSwordDrawCalls = 0;
    capturedFireSwordHand = nullptr;
    cameraCreates = cameraCopies = cameraClears = letterboxSize = 0;
    failSubCamera = false;
    fixturePakEquipment.clear();
    fixtureForcedForm = nullptr;
    registeredColliders.clear();
    gPlayState = &play;
    play.state.running = true;
    fixtureRando = rando;
    storyWrites = infoWrites = grants = discoveries = offered = rendered = 0;
    facing = true;
    gSaveContext.linkAge = play.linkAgeOnLoad = adult ? LINK_AGE_ADULT : LINK_AGE_CHILD;
    gSaveContext.entranceIndex = 0x11E;
    gSaveContext.seqId = play.sequenceCtx.seqId = playingBgm = 0x3E;
    gSaveContext.natureAmbienceId = play.sequenceCtx.natureAmbienceId = NATURE_ID_NONE;
    gSaveContext.inventory.equipment = 0x1100;
    memset(gSaveContext.inventory.items, ITEM_NONE, sizeof(gSaveContext.inventory.items));
    memset(gSaveContext.equips.buttonItems, ITEM_NONE, sizeof(gSaveContext.equips.buttonItems));
    memset(gSaveContext.equips.cButtonSlots, SLOT_NONE, sizeof(gSaveContext.equips.cButtonSlots));
    gSaveContext.equips.equipment = 0x1100;
    gSaveContext.childEquips = gSaveContext.adultEquips = gSaveContext.equips;
    gSaveContext.childEquips.equipment = gSaveContext.adultEquips.equipment = 0;
    play.sceneNum = SCENE_LOST_WOODS;
    play.roomCtx.curRoom.num = 10;
    play.player.actor.world.pos = { -720.0f, -56.0f, -2368.0f };
    play.player.actor.floorHeight = -56.0f;
    play.player.actor.bgCheckFlags = BGCHECKFLAG_GROUND;
    play.player.actor.shape.rot.y = 22000;
    play.player.currentSwordItemId = ITEM_SWORD_KOKIRI;
    play.player.leftHandType = PLAYER_MODELTYPE_LH_OPEN;
    play.player.leftHandDLists = &gPlayerLeftHandClosedDLs[gSaveContext.linkAge];
    sword.actor.id = ACTOR_BG_TOKI_SWD;
    sword.actor.params = params;
    sword.actor.room = 10;
    sword.actor.world.pos = { -736.0f, -63.0f, -2395.0f };
    sword.actor.shape.rot.y = 0x4000; // Quarter-turn makes expected positions hand-checkable.
    sword.actor.draw = BgTokiSwd_Draw;
    sword.actor.xzDistToPlayer = 31.0f;
    sword.actor.yDistToPlayer = 7.0f;
    sword.actor.yawTowardsPlayer = play.player.actor.shape.rot.y + 0x8000;
    play.player.getItemDirection = 0x6000;
}

static void CheckProgressionUnchanged(const SaveContext& before) {
    REQUIRE(memcmp(&before.inventory, &gSaveContext.inventory, sizeof(Inventory)) == 0);
    REQUIRE(memcmp(before.eventChkInf, gSaveContext.eventChkInf, sizeof(before.eventChkInf)) == 0);
    REQUIRE(memcmp(before.infTable, gSaveContext.infTable, sizeof(before.infTable)) == 0);
    REQUIRE(memcmp(before.itemGetInf, gSaveContext.itemGetInf, sizeof(before.itemGetInf)) == 0);
    REQUIRE(storyWrites == 0 && infoWrites == 0 && grants == 0 && discoveries == 0);
}

static void CheckLocalScript(CutsceneData* script, bool adult) {
    REQUIRE(script != nullptr && script != D_808BB2F0 && script != D_808BB7A0);
    size_t word = 2;
    int eyes = 0, ats = 0, cues = 0, fades = 0;
    for (int entry = 0; entry < script[0].i; ++entry) {
        int type = script[word++].i;
        REQUIRE(word < 512);
        if (type == CS_CMD_CAM_EYE || type == CS_CMD_CAM_AT) {
            word += 2;
            if (type == CS_CMD_CAM_EYE && eyes == 0) {
                REQUIRE(script[word + 2].s[0] == (adult ? -846 : -782));
                REQUIRE(script[word + 2].s[1] == (adult ? -30 : -29));
                REQUIRE(script[word + 3].s[0] == (adult ? -2395 : -2347));
                REQUIRE(script[word + 1].f == 60.0f);
            }
            const bool childOpening = !adult && (type == CS_CMD_CAM_EYE ? eyes : ats) == 0;
            for (;;) {
                REQUIRE(word < 512);
                if (childOpening) {
                    REQUIRE(script[word + 2].s[1] == -29); // Level eye and aim through the opening.
                    REQUIRE(script[word].b[1] == 0);
                }
                if (script[word].b[0] == CS_CMD_STOP) {
                    break;
                }
                word += 4;
            }
            word += 4;
            if (type == CS_CMD_CAM_EYE)
                eyes++;
            else
                ats++;
        } else if (type == CS_CMD_SET_PLAYER_ACTION) {
            REQUIRE(script[word++].i == 1);
            REQUIRE(script[word].s[0] == 0xC); // Native sword cue, not a substitute action.
            REQUIRE(script[word + 2].s[0] == 0x4000);
            REQUIRE(script[word + 3].i == (adult ? -746 : -684));
            REQUIRE(script[word + 4].i == (adult ? -103 : -77));
            REQUIRE(script[word + 5].i == -2396);
            word += 12;
            cues++;
        } else {
            // No destination, misc, or environment command can reach the engine.
            REQUIRE(type == CS_CMD_SCENE_TRANS_FX);
            REQUIRE(script[word + 1].s[1] == (adult ? 160 : 180));
            REQUIRE(script[word + 2].s[0] == (adult ? 179 : 199));
            REQUIRE(script[word + 2].s[1] == script[word + 2].s[0]);
            word += 3;
            fades++;
        }
    }
    REQUIRE(eyes == 2 && ats == 2 && cues == 1 && fades == 1);
    REQUIRE(script[word].i == -1);
}

static void RunInteraction(bool adult, bool rando, bool interrupted = false, s16 entrance = 0x11E) {
    PlayState play;
    BgTokiSwd sword;
    Reset(play, sword, adult, rando);
    gSaveContext.entranceIndex = entrance;
    // Distinct permanent state catches accidental zeroing as well as grants.
    gSaveContext.eventChkInf[1] = 0x2492;
    gSaveContext.infTable[29] = 0x1234;
    gSaveContext.itemGetInf[2] = 0xA581;
    gSaveContext.inventory.questItems = 0x204001;
    auto before = gSaveContext;
    const auto spawn = play.player.actor.world.pos;
    const auto yaw = play.player.actor.shape.rot.y;
    BgTokiSwd_Init(&sword.actor, &play);
    BgTokiSwd_Update(&sword.actor, &play);
    REQUIRE(play.player.interactRangeActor == &sword.actor); // Usable without Prelude or an owned sword.
    CheckProgressionUnchanged(before);
    if (!adult) {
        BgTokiSwd_Draw(&sword.actor, &play);
        REQUIRE(rendered == 1); // Decorative sword remains visible in shuffled-sword saves.
    }
    sword.actor.parent = &play.player.actor;
    BgTokiSwd_Update(&sword.actor, &play);
    CheckLocalScript(static_cast<CutsceneData*>(play.csCtx.segment), adult);
    REQUIRE(gSaveContext.cutsceneTrigger == 1);
    CheckProgressionUnchanged(before);

    LinkAnimationHeader animation{};
    PlayerAgeProperties age{ &animation };
    play.player.ageProperties = &age;
    func_808519EC(&play, &play.player, nullptr);
    REQUIRE(fabsf(play.player.actor.world.pos.x + 716) < 0.01f);
    REQUIRE(fabsf(play.player.actor.world.pos.y + 61) < 0.01f);
    REQUIRE(fabsf(play.player.actor.world.pos.z + 2395) < 0.01f);
    REQUIRE(play.player.actor.shape.rot.y == -0x4000);
    if (adult) {
        REQUIRE(play.player.heldItemAction == PLAYER_IA_SWORD_CS);
        REQUIRE(play.player.nextModelGroup == PLAYER_MODELGROUP_SWORD);
        CheckProgressionUnchanged(before);
    }
    play.csCtx.state = CS_STATE_SKIPPABLE_EXEC;
    play.csCtx.frames = 100;
    f32 childSwordFloor = 999.0f;
    REQUIRE(!BgTokiSwd_GetChildSwordPullFloor(&play, &play.player, &childSwordFloor));
    sword.actor.parent = &play.player.actor; // Native frame70/87 sword handoff.
    BgTokiSwd_Update(&sword.actor, &play);
    REQUIRE((sword.actor.draw != nullptr) == adult);
    if (!adult) {
        REQUIRE(!BgTokiSwd_GetChildSwordPullFloor(&play, &play.player, &childSwordFloor));
        play.player.leftHandDLists = &gPlayerLeftHandBgsDLs[LINK_AGE_CHILD];
        REQUIRE(BgTokiSwd_GetChildSwordPullFloor(&play, &play.player, &childSwordFloor));
        REQUIRE(childSwordFloor == sword.actor.floorHeight);
    } else {
        REQUIRE(!BgTokiSwd_GetChildSwordPullFloor(&play, &play.player, &childSwordFloor));
    }
    REQUIRE(sword.ageSwapFrame == (adult ? 180 : 200));
    play.csCtx.frames = sword.ageSwapFrame - 1;
    play.envCtx.fillScreen = true; // The native flash command has reached full opacity.
    play.envCtx.screenFillColor[3] = 255;
    play.state.input[0].press.button = BTN_B;
    BgTokiSwd_Update(&sword.actor, &play);
    REQUIRE(play.envCtx.fillScreen && play.envCtx.screenFillColor[3] == 255);
    REQUIRE(play.transitionTrigger == TRANS_TRIGGER_OFF);
    play.state.input[0].press.button = 0;
    if (interrupted)
        play.csCtx.state = CS_STATE_UNSKIPPABLE_INIT;
    else
        play.csCtx.frames++;
    BgTokiSwd_Update(&sword.actor, &play);
    REQUIRE(play.transitionTrigger == TRANS_TRIGGER_START);
    REQUIRE(play.transitionType == TRANS_TYPE_FADE_WHITE);
    REQUIRE(gSaveContext.nextTransitionType == TRANS_TYPE_FADE_WHITE);
    REQUIRE(gSaveContext.cutsceneTransitionControl == 1);
    REQUIRE(!BgTokiSwd_GetChildSwordPullFloor(&play, &play.player, &childSwordFloor));
    REQUIRE(play.linkAgeOnLoad == (adult ? LINK_AGE_CHILD : LINK_AGE_ADULT));
    REQUIRE(play.nextEntranceIndex == entrance && play.sceneNum == SCENE_LOST_WOODS);
    REQUIRE(gSaveContext.respawnFlag == 1 && gSaveContext.respawn[0].roomIndex == 10);
    REQUIRE(memcmp(&spawn, &gSaveContext.respawn[0].pos, sizeof(spawn)) == 0);
    REQUIRE(gSaveContext.respawn[0].yaw == yaw);
    REQUIRE(gSaveContext.cutsceneIndex == 0 && gSaveContext.cutsceneTrigger == 0);
    REQUIRE(playingBgm == NA_BGM_MASTER_SWORD);
    // Both Lost Woods entrance policies must restart normal music on local reload.
    static const bool continueBgm[] = {
#define DEFINE_ENTRANCE(name, scene, spawn, continues, title, fadeOut, fadeIn) continues,
#include "tables/entrance_table.h"
#undef DEFINE_ENTRANCE
    };
    if (!continueBgm[entrance]) {
        gSaveContext.seqId = (u8)NA_BGM_DISABLED;
        gSaveContext.natureAmbienceId = NATURE_ID_DISABLED;
    }
    Environment_PlaySceneSequence(&play);
    REQUIRE(playingBgm == play.sequenceCtx.seqId);
    BgTokiSwd_Update(&sword.actor, &play);
    REQUIRE(play.linkAgeOnLoad == (adult ? LINK_AGE_CHILD : LINK_AGE_ADULT));
    // TRANS_MODE_INSTANT clears the trigger before the final Actor_UpdateAll.
    play.state.running = false;
    play.transitionTrigger = TRANS_TRIGGER_OFF;
    BgTokiSwd_Update(&sword.actor, &play);
    REQUIRE(play.linkAgeOnLoad == (adult ? LINK_AGE_CHILD : LINK_AGE_ADULT));
    Fixture_PlayDestroyAgeHandoff(&play); // Actual teardown block, including extended equipment validation.
    REQUIRE(gSaveContext.equips.buttonItems[0] == ITEM_NONE);
    REQUIRE((gSaveContext.equips.equipment & 0xF) == 0);
    CheckProgressionUnchanged(before);
    play.playerRemoved = true; // Player category is destroyed before the sword's PROP category.
    BgTokiSwd_Destroy(&sword.actor, &play);
    REQUIRE(sword.localCutscene == nullptr && play.csCtx.segment == nullptr);
    REQUIRE(play.linkAgeOnLoad == (adult ? LINK_AGE_CHILD : LINK_AGE_ADULT));
}

static void CheckResetDuringCutscene() {
    PlayState play;
    BgTokiSwd sword;
    Reset(play, sword);
    auto before = gSaveContext;
    BgTokiSwd_Init(&sword.actor, &play);
    sword.actor.parent = &play.player.actor;
    BgTokiSwd_Update(&sword.actor, &play);
    play.csCtx.state = CS_STATE_SKIPPABLE_EXEC;
    play.csCtx.frames = 100;
    // Soft reset tears down the game without setting transitionTrigger.
    play.state.running = false;
    BgTokiSwd_Update(&sword.actor, &play);
    Fixture_PlayDestroyAgeHandoff(&play);
    play.playerRemoved = true;
    BgTokiSwd_Destroy(&sword.actor, &play);
    REQUIRE(play.linkAgeOnLoad == LINK_AGE_CHILD && play.transitionTrigger == TRANS_TRIGGER_OFF);
    REQUIRE(sword.localCutscene == nullptr && play.csCtx.segment == nullptr && play.csCtx.linkAction == nullptr);
    REQUIRE(gSaveContext.cutsceneTrigger == 0 && gSaveContext.cutsceneIndex == 0);
    REQUIRE(interactor.hooks.empty());
    CheckProgressionUnchanged(before);
}

static void CheckInterruptedCeremony() {
    for (int interrupted = 0; interrupted < 4; ++interrupted) {
        PlayState play;
        BgTokiSwd sword;
        Reset(play, sword);
        BgTokiSwd_Init(&sword.actor, &play);
        sword.actor.parent = &play.player.actor;
        BgTokiSwd_Update(&sword.actor, &play);
        play.csCtx.state = CS_STATE_SKIPPABLE_EXEC;
        play.csCtx.frames = 21;
        play.state.input[0].press.button = BTN_B;
        BgTokiSwd_Update(&sword.actor, &play);
        REQUIRE(!play.envCtx.fillScreen);
        play.state.running = interrupted != 1;
        if (interrupted >= 2) {
            play.csCtx.segment = D_808BB2F0; // A different cutscene replaces this one.
        }
        if (interrupted == 3) {
            play.envCtx.fillScreen = true;
            play.envCtx.screenFillColor[0] = 12; // Another effect owns this fill.
        }
        BgTokiSwd_Update(&sword.actor, &play);
        BgTokiSwd_Destroy(&sword.actor, &play);
        REQUIRE(!!play.envCtx.fillScreen == (interrupted == 3));
        if (interrupted == 3) {
            REQUIRE(play.envCtx.screenFillColor[0] == 12);
        }
        REQUIRE(play.transitionTrigger == TRANS_TRIGGER_OFF && play.linkAgeOnLoad == LINK_AGE_CHILD);
    }
    puts("PASS interrupted ceremony respects other screen effects and leaves age unchanged");
}

// The previous sampled frame has already been consumed. Its raw root lives in prevTransl,
// while jointTable[0] has returned to the base pose, until a new sample replaces it.
static void SeedPedestalRoot(Player& player) {
    player.actor.scale = { 0.01f, 0.01f, 0.01f };
    player.skelAnime.movementFlags = 0x8F;
    player.skelAnime.baseTransl = player.skelAnime.jointTable[0] = { -57, 3377, 0 };
    player.skelAnime.prevTransl = { 100, 2350, 600 };
    player.skelAnime.prevRot = player.actor.shape.rot.y;
}

static void FlushPedestalMovement(PlayState& play, Player& player, bool held) {
    const Vec3f before = player.actor.world.pos;
    rootMovementYScale = -1.0f;
    Fixture_PlayerAnimationMove(&play, &player);
    REQUIRE(rootMovementYScale == 1.0f);
    Fixture_FlushPlayerMove(&play, &player, rootMovementYScale);
    REQUIRE((memcmp(&before, &player.actor.world.pos, sizeof(Vec3f)) == 0) == held);
    REQUIRE(!(player.skelAnime.movementFlags & ANIM_FLAG_NOMOVE));
}

static void CheckChildRootMovement() {
    PlayState play;
    BgTokiSwd sword;
    Reset(play, sword);
    sword.actor.world.pos.y = -65.0f; // Current authored sword anchor must stay untouched.
    PlayerAgeProperties age{ nullptr, nullptr, 0.64f };
    play.player.ageProperties = &age;
    BgTokiSwd_Init(&sword.actor, &play);
    sword.actor.parent = &play.player.actor;
    BgTokiSwd_Update(&sword.actor, &play);
    play.csCtx.state = CS_STATE_SKIPPABLE_EXEC;
    play.player.skelAnime.movementFlags = 12;
    play.player.skelAnime.curFrame = 86;
    func_80851A50(&play, &play.player, nullptr);
    Fixture_PlayerAnimationMove(&play, &play.player);
    REQUIRE(rootMovementYScale == 1.0f); // The original reach still moves vertically.
    REQUIRE(!(play.player.skelAnime.movementFlags & ANIM_FLAG_NOMOVE));
    play.player.skelAnime.curFrame = 87;
    func_80851A50(&play, &play.player, nullptr);
    BgTokiSwd_Update(&sword.actor, &play);
    REQUIRE(sword.actor.draw == nullptr);
    play.player.actor.world.pos.y = -43.0f;
    const auto before = play.player.actor.world.pos;
    for (float expected : { -47.0f, -51.0f, -55.0f, -59.0f, -59.0f }) {
        Fixture_PlayerAnimationMove(&play, &play.player);
        REQUIRE(rootMovementYScale == 0.0f && play.player.actor.world.pos.y == expected);
        REQUIRE(play.player.skelAnime.movementFlags & ANIM_FLAG_NOMOVE);
        play.player.skelAnime.movementFlags &= ~ANIM_FLAG_NOMOVE; // Cleared by the animation queue each update.
        REQUIRE(play.player.actor.world.pos.x == before.x && play.player.actor.world.pos.z == before.z);
        REQUIRE(sword.actor.world.pos.y == -65.0f);
    }
    // Stock actors, remote players and adult movement retain their native scale.
    Player remote = play.player;
    Fixture_PlayerAnimationMove(&play, &remote);
    REQUIRE(rootMovementYScale == 1.0f);
    sword.actor.params = 0;
    play.player.skelAnime.movementFlags = 8;
    Fixture_PlayerAnimationMove(&play, &play.player);
    REQUIRE(rootMovementYScale == 0.64f);
    sword.actor.params = BG_TOKI_SWD_TIME_PEDESTAL;
    gSaveContext.linkAge = LINK_AGE_ADULT;
    Fixture_PlayerAnimationMove(&play, &play.player);
    REQUIRE(rootMovementYScale == 0.64f);
    REQUIRE(!(play.player.skelAnime.movementFlags & ANIM_FLAG_NOMOVE));
    sword.actor.parent = &play.player.actor;
    BgTokiSwd_Update(&sword.actor, &play);
    REQUIRE(sword.actor.draw != nullptr);
    Fixture_PlayerAnimationMove(&play, &play.player);
    REQUIRE(play.player.skelAnime.movementFlags & ANIM_FLAG_NOMOVE);
    BgTokiSwd_Destroy(&sword.actor, &play);
    puts("PASS post-handoff child feet ease to the stump without moving the sword anchor or other players");
}

static void CheckExtendedHandoff() {
    PlayState play;
    BgTokiSwd sword;
    Reset(play, sword);
    neiSave.extEquipSword = gExtEquipState.currentExtSword = 2; // Child-only Four Sword.
    neiSave.extEquipOwnedBits = 0x20000;
    gSaveContext.equips.buttonItems[0] = ITEM_EXT_SWORD_2;
    const auto before = gSaveContext;
    SwitchAgeWithoutProgression();
    Fixture_PlayDestroyAgeHandoff(&play);
    REQUIRE(neiSave.extEquipSword == 0 && gExtEquipState.currentExtSword == 0);
    REQUIRE(neiSave.extEquipOwnedBits == 0x20000);
    REQUIRE(gSaveContext.equips.buttonItems[0] == ITEM_NONE);
    CheckProgressionUnchanged(before);

    Reset(play, sword, true);
    neiSave.extEquipSword = gExtEquipState.currentExtSword = 1; // Byrna is available to both ages.
    neiSave.extEquipOwnedBits = 0x10000;
    gSaveContext.equips.buttonItems[0] = ITEM_EXT_SWORD_1;
    auto ownedBefore = gSaveContext;
    SwitchAgeWithoutProgression();
    Fixture_PlayDestroyAgeHandoff(&play);
    REQUIRE(neiSave.extEquipSword == 1 && gExtEquipState.currentExtSword == 1);
    REQUIRE(neiSave.extEquipOwnedBits == 0x10000);
    REQUIRE(gSaveContext.equips.buttonItems[0] == ITEM_EXT_SWORD_1);
    CheckProgressionUnchanged(ownedBefore);
}

static void CheckRepeatedOwnedLoadouts() {
    PlayState play;
    BgTokiSwd sword;
    Reset(play, sword);
    gSaveContext.inventory.equipment = 0x1137; // All three swords, both normal shields, base clothes.
    gSaveContext.inventory.items[SLOT_BOTTLE_1] = ITEM_POTION_RED;
    gSaveContext.equips.equipment = 0x1111;
    gSaveContext.equips.buttonItems[0] = ITEM_SWORD_KOKIRI;
    gSaveContext.equips.buttonItems[1] = ITEM_BOTTLE;
    gSaveContext.equips.cButtonSlots[0] = SLOT_BOTTLE_1;
    gSaveContext.adultEquips = gSaveContext.equips;
    gSaveContext.adultEquips.equipment = 0x1123;
    gSaveContext.adultEquips.buttonItems[0] = ITEM_SWORD_BGS;
    const auto before = gSaveContext;
    for (int cycle = 0; cycle < 6; ++cycle) {
        const bool adult = gSaveContext.linkAge == LINK_AGE_ADULT;
        BgTokiSwd_Init(&sword.actor, &play);
        sword.actor.parent = &play.player.actor;
        BgTokiSwd_Update(&sword.actor, &play);
        play.csCtx.state = CS_STATE_SKIPPABLE_EXEC;
        play.csCtx.frames = sword.ageSwapFrame;
        BgTokiSwd_Update(&sword.actor, &play);
        Fixture_PlayDestroyAgeHandoff(&play);
        REQUIRE(gSaveContext.equips.buttonItems[0] == (adult ? ITEM_SWORD_KOKIRI : ITEM_SWORD_BGS));
        REQUIRE(gSaveContext.equips.equipment == (adult ? 0x1111 : 0x1123));
        REQUIRE(gSaveContext.equips.buttonItems[1] == ITEM_POTION_RED);
        CheckProgressionUnchanged(before);
        BgTokiSwd_Destroy(&sword.actor, &play);
        gSaveContext.linkAge = play.linkAgeOnLoad; // Player_Destroy's actual age commit.
        REQUIRE(interactor.hooks.size() == 1);
        auto suppressVoidDamage = interactor.hooks.begin()->second;
        bool inflictDamage = true;
        suppressVoidDamage(&inflictDamage);
        REQUIRE(!inflictDamage && interactor.hooks.empty());
        play.transitionTrigger = TRANS_TRIGGER_OFF;
        play.csCtx = {};
        sword.actor.draw = BgTokiSwd_Draw;
    }
}

static void CheckStockAndInactivePaths() {
    PlayState play;
    BgTokiSwd sword;
    for (s16 params : { (s16)-1, (s16)0, (s16)0x4C56, (s16)0x4C58 }) {
        Reset(play, sword, false, true, params);
        BgTokiSwd_Init(&sword.actor, &play);
        REQUIRE(play.player.currentSwordItemId == ITEM_NONE); // Existing randomizer init remains.
        BgTokiSwd_Update(&sword.actor, &play);
        REQUIRE(storyWrites == 1); // Existing chamber discovery remains for stock parameters.
        BgTokiSwd_Destroy(&sword.actor, &play);
    }
    Reset(play, sword, true, false, -1);
    BgTokiSwd_Init(&sword.actor, &play);
    BgTokiSwd_Update(&sword.actor, &play);
    REQUIRE(offered == 0); // Stock adult actor still requires Prelude of Light.

    Reset(play, sword);
    LinkAnimationHeader animation{};
    PlayerAgeProperties age{ &animation };
    play.player.ageProperties = &age;
    play.player.interactRangeActor = &sword.actor;
    func_808519EC(&play, &play.player, nullptr); // Exact parameter without an active local script is insufficient.
    REQUIRE(play.player.actor.world.pos.x == -1 && play.player.actor.world.pos.y == 70 &&
            play.player.actor.world.pos.z == 20 && play.player.actor.shape.rot.y == -0x8000);

    Reset(play, sword);
    SwitchAge();
    REQUIRE(discoveries == 1);
    Fixture_PlayDestroyAgeHandoff(&play);
    REQUIRE(gSaveContext.equips.buttonItems[0] == ITEM_SWORD_MASTER); // Existing Time Gate handoff is unchanged.
    auto save = gSaveContext;
    gPlayState = nullptr;
    SwitchAgeWithoutProgression();
    SwitchAge();
    REQUIRE(memcmp(&save, &gSaveContext, sizeof(save)) == 0);
}

static void CheckRejectedScripts() {
    std::vector<CutsceneData> source(D_808BB2F0, D_808BB2F0 + gMasterSwordChildCutsceneWordCount);
    std::vector<CutsceneData> output(source.size());
    Vec3f origin = { -736, -63, -2395 };
    s16 frame = -1;
    REQUIRE(TimePedestalCutscene_Build(output.data(), output.size() - 1, source.data(), source.size(), &origin, 0,
                                       &frame) == 0);
    source[2].i = CS_CMD_PLAYBGM; // A new, unsupported command cannot silently acquire behavior.
    REQUIRE(TimePedestalCutscene_Build(output.data(), output.size(), source.data(), source.size(), &origin, 0,
                                       &frame) == 0);
    source.assign(D_808BB2F0, D_808BB2F0 + gMasterSwordChildCutsceneWordCount);
    REQUIRE(TimePedestalCutscene_Build(output.data(), output.size(), source.data(), 8, &origin, 0, &frame) == 0);
    origin.x = 40000;
    REQUIRE(TimePedestalCutscene_Build(output.data(), output.size(), source.data(), source.size(), &origin, 0,
                                       &frame) == 0);
    REQUIRE(memcmp(source.data(), D_808BB2F0, source.size() * sizeof(CutsceneData)) == 0);
}

static void CheckPostRespawnEmptyB() {
    for (u8 status : { (u8)BTN_ENABLED, (u8)ITEM_SWORD_MASTER }) {
        PlayState play;
        BgTokiSwd sword;
        Reset(play, sword);
        SwitchAgeWithoutProgression();
        Fixture_PlayDestroyAgeHandoff(&play);
        gSaveContext.linkAge = play.linkAgeOnLoad;
        play.transitionTrigger = TRANS_TRIGGER_OFF;
        REQUIRE(gSaveContext.infTable[29] == 0 && gSaveContext.equips.buttonItems[0] == ITEM_NONE);
        auto before = gSaveContext;
        for (u8 restriction : { 0, 1 }) {
            gSaveContext.buttonStatus[0] = status;
            play.interfaceCtx.restrictions.bButton = restriction;
            Fixture_HudRestore(&play);
            REQUIRE(gSaveContext.equips.buttonItems[0] == ITEM_NONE);
        }
        gSaveContext.buttonStatus[0] = status;
        func_80084BF4(&play, 1);
        REQUIRE(gSaveContext.equips.buttonItems[0] == ITEM_NONE);
        gSaveContext.buttonStatus[0] = status;
        Play_PerformSave(&play);
        REQUIRE(savedB == ITEM_NONE && gSaveContext.equips.buttonItems[0] == ITEM_NONE);
        Fixture_AdultLoadRepair();
        REQUIRE(gSaveContext.equips.buttonItems[0] == ITEM_NONE);
        CheckProgressionUnchanged(before);

        // A real equipped sword still participates in the existing temp-B restore.
        gSaveContext.inventory.equipment |= 2;
        gSaveContext.equips.equipment |= 2;
        gSaveContext.buttonStatus[0] = ITEM_SWORD_MASTER;
        Fixture_HudRestore(&play);
        REQUIRE(gSaveContext.equips.buttonItems[0] == ITEM_SWORD_MASTER);
        gSaveContext.equips.buttonItems[0] = ITEM_BOW;
        Play_PerformSave(&play);
        REQUIRE(savedB == ITEM_SWORD_MASTER && gSaveContext.equips.buttonItems[0] == ITEM_BOW);
    }
}

static void CheckSavedAdultWithoutSword() {
    for (bool rando : { false, true }) {
        for (bool shuffle : { false, true }) {
            PlayState play;
            BgTokiSwd sword;
            Reset(play, sword, false, rando);
            shuffleMasterSword = shuffle;
            SwitchAgeWithoutProgression();
            Fixture_PlayDestroyAgeHandoff(&play);
            gSaveContext.linkAge = play.linkAgeOnLoad;
            const auto before = gSaveContext;
            REQUIRE(neiSave.timePedestalNoMasterSwordRepair == 1);
            NeiSave_Save(gSaveContext, 0, true);
            neiSave = {};
            NeiSave_Load();
            REQUIRE(neiSave.timePedestalNoMasterSwordRepair == 1);
            Fixture_AdultLoadRepair();
            CheckProgressionUnchanged(before);

            // A real award ends the opt-in; Ganon's later loss keeps stock recovery.
            Item_Give(&play, ITEM_SWORD_MASTER);
            REQUIRE(neiSave.timePedestalNoMasterSwordRepair == 0);
            neiSave.timePedestalNoMasterSwordRepair = 1; // Also cover a direct/FleetSync ownership update.
            Inventory_DeleteEquipment(&play, EQUIP_TYPE_SWORD);
            REQUIRE(neiSave.timePedestalNoMasterSwordRepair == 0);
            Fixture_AdultLoadRepair();
            REQUIRE(!!CHECK_OWNED_EQUIP(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_MASTER) == (!rando || !shuffle));

            // Missing metadata (old saves) defaults to the unchanged native repair.
            metadataStore.data.clear();
            NeiSave_Load();
            REQUIRE(neiSave.timePedestalNoMasterSwordRepair == 0);
            gSaveContext.inventory.equipment &= ~OWNED_EQUIP_FLAG(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_MASTER);
            Fixture_AdultLoadRepair();
            REQUIRE(!!CHECK_OWNED_EQUIP(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_MASTER) == (!rando || !shuffle));

            gSaveContext.inventory.equipment |= OWNED_EQUIP_FLAG(EQUIP_TYPE_SWORD, EQUIP_INV_SWORD_MASTER);
            neiSave.timePedestalNoMasterSwordRepair = 1;
            NeiSave_Save(gSaveContext, 0, true);
            REQUIRE(neiSave.timePedestalNoMasterSwordRepair == 0);
            neiSave.timePedestalNoMasterSwordRepair = 1;
            Fixture_AdultLoadRepair();
            REQUIRE(neiSave.timePedestalNoMasterSwordRepair == 0);
        }
    }
}

static void CheckStorySkipSetting(bool adult, bool rando, int setting, u16 buttons) {
    PlayState play;
    BgTokiSwd sword;
    Reset(play, sword, adult, rando);
    skipStorySetting = setting;
    const auto before = gSaveContext;
    const auto spawn = play.player.actor.world.pos;
    const auto yaw = play.player.actor.shape.rot.y;
    BgTokiSwd_Init(&sword.actor, &play);
    sword.actor.parent = &play.player.actor;
    BgTokiSwd_Update(&sword.actor, &play);
    play.state.input[0].press.button = play.state.input[0].cur.button = buttons;
    BgTokiSwd_Update(&sword.actor, &play);
    REQUIRE(play.transitionTrigger == TRANS_TRIGGER_OFF); // Wait for native camera startup.
    play.csCtx.state = CS_STATE_SKIPPABLE_EXEC;
    play.csCtx.frames = 20;
    BgTokiSwd_Update(&sword.actor, &play);
    REQUIRE(play.transitionTrigger == TRANS_TRIGGER_OFF);
    play.csCtx.frames = 21;
    const Vec3f ceremonyPos = { -716.0f, -61.0f, -2395.0f };
    play.player.actor.world.pos = ceremonyPos;
    BgTokiSwd_Update(&sword.actor, &play);
    const bool automaticSkip = setting < 0 ? rando : setting != 0;
    // The Temple's story setting can branch on frame 21. Inputs cannot arm a separate fade.
    REQUIRE((play.transitionTrigger == TRANS_TRIGGER_START) == automaticSkip);
    REQUIRE(!play.envCtx.fillScreen);
    if (automaticSkip) {
        REQUIRE(play.transitionType == TRANS_TYPE_FADE_WHITE);
        REQUIRE(gSaveContext.nextTransitionType == TRANS_TYPE_FADE_WHITE);
        REQUIRE(gSaveContext.cutsceneTransitionControl == 1);
        REQUIRE(memcmp(&play.player.actor.world.pos, &ceremonyPos, sizeof(Vec3f)) == 0);
        REQUIRE(play.linkAgeOnLoad == (adult ? LINK_AGE_CHILD : LINK_AGE_ADULT));
        REQUIRE(gSaveContext.respawn[0].roomIndex == 10);
        REQUIRE(memcmp(&spawn, &gSaveContext.respawn[0].pos, sizeof(spawn)) == 0);
        REQUIRE(gSaveContext.respawn[0].yaw == yaw);
        REQUIRE(play.nextEntranceIndex == before.entranceIndex);
        REQUIRE(gSaveContext.cutsceneTrigger == 0 && gSaveContext.cutsceneIndex == 0);
        BgTokiSwd_Update(&sword.actor, &play); // A second update must not reverse the swap.
        REQUIRE(play.linkAgeOnLoad == (adult ? LINK_AGE_CHILD : LINK_AGE_ADULT));
    }
    CheckProgressionUnchanged(before);
    REQUIRE(memcmp(&before.equips, &gSaveContext.equips, sizeof(ItemEquips)) == 0);
    BgTokiSwd_Destroy(&sword.actor, &play);
}

static void CheckChildSwordRendering() {
    PlayState play;
    BgTokiSwd sword;
    Reset(play, sword);
    const auto before = gSaveContext;
    BgTokiSwd_Init(&sword.actor, &play);
    sword.actor.parent = &play.player.actor;
    BgTokiSwd_Update(&sword.actor, &play);
    play.csCtx.state = CS_STATE_SKIPPABLE_EXEC;
    replaceHandHook = true;
    Gfx* dl = &emptyHand;
    play.player.skelAnime.curFrame = 86;
    func_80851A50(&play, &play.player, nullptr);
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &emptyHand); // Sword is still in the pedestal before the real handoff.
    play.player.skelAnime.curFrame = 87;
    func_80851A50(&play, &play.player, nullptr);
    REQUIRE(sword.actor.parent == &play.player.actor);
    BgTokiSwd_Update(&sword.actor, &play);
    REQUIRE(sword.actor.draw == nullptr);
    REQUIRE(play.player.leftHandDLists == &gPlayerLeftHandBgsDLs[LINK_AGE_CHILD]);
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &nativeSword); // Late empty-hand hooks must not erase the ceremony sword.
    const Vec3s originalSwordRot = { 0x1234, 0x2345, 0x3456 };
    Vec3s swordRot = originalSwordRot;
    Fixture_ApplyLateHandOverridesWithRot(&play, &play.player, PLAYER_LIMB_L_HAND, &dl, &swordRot);
    REQUIRE(swordRot.x == originalSwordRot.x && swordRot.y == originalSwordRot.y &&
            swordRot.z == originalSwordRot.z); // Canonical ceremonial DL already matches the native animation.
    Vec3s armRot = originalSwordRot;
    Fixture_ApplyLateHandOverridesWithRot(&play, &play.player, PLAYER_LIMB_L_FOREARM, &dl, &armRot);
    REQUIRE(armRot.x == originalSwordRot.x && armRot.y == originalSwordRot.y && armRot.z == originalSwordRot.z);
    altActive = true;
    swordRot = originalSwordRot;
    Fixture_ApplyLateHandOverridesWithRot(&play, &play.player, PLAYER_LIMB_L_HAND, &dl, &swordRot);
    REQUIRE(dl == &altSword);
    REQUIRE(swordRot.x == originalSwordRot.x && swordRot.y == originalSwordRot.y &&
            swordRot.z == originalSwordRot.z); // Same ceremonial resource contract.
    altActive = false;
    customMasterAsset = true; // Only the custom-equipment path is replaced, not the legacy child DL.
    swordRot = originalSwordRot;
    Fixture_ApplyLateHandOverridesWithRot(&play, &play.player, PLAYER_LIMB_L_HAND, &dl, &swordRot);
    REQUIRE(dl == &customHandSword);
    REQUIRE(swordRot.x == originalSwordRot.x && swordRot.y == originalSwordRot.y &&
            swordRot.z == originalSwordRot.z); // Sword registration must leave the animated fist unchanged.
    altAssetsSetting = false;
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &nativeSword);
    altAssetsSetting = true;
    pakActive = true;
    fixturePakEquipment = {
        { 0x5098, &emptyHand }, { 0x5448, &wrongSword }, { 0x5458, &wrongSword }, { 0x5450, &pakSword }
    };
    // The new local Gerudo owner must suppress generic Pak equipment while
    // preserving the exact Master Sword slot selection on removal.
    REQUIRE(PakLoader_GetEquipDL(&play.player, PLAYER_LIMB_L_HAND) == &pakSword);
    fixtureForcedForm = "gerudo";
    REQUIRE(PakLoader_GetEquipDL(&play.player, PLAYER_LIMB_L_HAND) == nullptr);
    fixtureForcedForm = nullptr;
    REQUIRE(PakLoader_GetEquipDL(&play.player, PLAYER_LIMB_L_HAND) == &pakSword);
    // B is empty: the selected Master Sword slot must not depend on ownership or equipped blade.
    REQUIRE(gSaveContext.equips.buttonItems[0] == ITEM_NONE);
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &pakHandSword);
    for (u8 item : { ITEM_SWORD_KOKIRI, ITEM_SWORD_BGS, ITEM_SWORD_MASTER }) {
        gSaveContext.equips.buttonItems[0] = item;
        Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
        REQUIRE(dl == &pakHandSword && gSaveContext.equips.buttonItems[0] == item);
    }
    swordRot = originalSwordRot;
    Fixture_ApplyLateHandOverridesWithRot(&play, &play.player, PLAYER_LIMB_L_HAND, &dl, &swordRot);
    REQUIRE(dl == &pakHandSword);
    REQUIRE(swordRot.x == originalSwordRot.x && swordRot.y == originalSwordRot.y && swordRot.z == originalSwordRot.z);
    gSaveContext.equips.buttonItems[0] = before.equips.buttonItems[0];
    customMasterAsset = false;
    altActive = true;
    fixturePakEquipment.erase(0x5450);
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &altSword); // Unrelated custom hands/Kokiri/BGS are not a Master Sword fallback.
    fixturePakEquipment[0x5450] = PAK_DL_STUB;
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &altSword && !PakLoader_UsedCombinedDL(true));
    invisibleLink = true;
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == nullptr);
    invisibleLink = false;
    dl = &wrongSword;
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_R_HAND, &dl);
    REQUIRE(dl == &wrongSword);
    Player otherPlayer = play.player;
    Fixture_ApplyLateHandOverrides(&play, &otherPlayer, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &emptyHand); // Remote/dummy players must not inherit the local ceremony.
    sword.actor.params = 0;
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &emptyHand); // Stock pedestal remains outside this scoped fix.
    sword.actor.params = BG_TOKI_SWD_TIME_PEDESTAL;
    void* script = play.csCtx.segment;
    play.csCtx.segment = nullptr;
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &emptyHand);
    play.csCtx.segment = script;
    gSaveContext.linkAge = LINK_AGE_ADULT;
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &emptyHand);
    gSaveContext.linkAge = LINK_AGE_CHILD;
    sword.localCutsceneFinished = true;
    swordRot = originalSwordRot;
    Fixture_ApplyLateHandOverridesWithRot(&play, &play.player, PLAYER_LIMB_L_HAND, &dl, &swordRot);
    REQUIRE(dl == &emptyHand);
    REQUIRE(swordRot.x == originalSwordRot.x && swordRot.y == originalSwordRot.y && swordRot.z == originalSwordRot.z);
    CheckProgressionUnchanged(before);
    REQUIRE(memcmp(&before.equips, &gSaveContext.equips, sizeof(ItemEquips)) == 0);
    BgTokiSwd_Destroy(&sword.actor, &play);
}

static void CheckFireSwordHandLod() {
    for (bool adult : { false, true }) {
        for (bool usePak : { false, true }) {
            PlayState play;
            BgTokiSwd sword;
            Reset(play, sword, adult);
            pakActive = usePak;
            play.player.actor.scale.y = 0.01f;
            play.player.leftHandType = PLAYER_MODELTYPE_LH_SWORD;
            Gfx* hand = usePak ? &pakHandSword : &nativeSword;
            Fixture_DrawHandLod(&play, &play.player, PLAYER_LIMB_L_HAND, &wrongSword, hand);
            REQUIRE(fireSwordDrawCalls == 1 && capturedFireSwordHand == hand && drawnSword == hand);
            play.player.leftHandType = PLAYER_MODELTYPE_LH_BGS;
            Fixture_DrawHandLod(&play, &play.player, PLAYER_LIMB_L_HAND, &wrongSword, hand);
            REQUIRE(fireSwordDrawCalls == 2 && capturedFireSwordHand == hand && drawnSword == hand);
            // A different weapon owner, hidden hand or reflected pass still skips fire.
            play.player.leftHandType = PLAYER_MODELTYPE_LH_OPEN;
            Fixture_DrawHandLod(&play, &play.player, PLAYER_LIMB_L_HAND, &wrongSword, hand);
            REQUIRE(fireSwordDrawCalls == 2);
            play.player.leftHandType = PLAYER_MODELTYPE_LH_SWORD;
            Fixture_DrawHandLod(&play, &play.player, PLAYER_LIMB_L_HAND, &wrongSword, nullptr);
            REQUIRE(fireSwordDrawCalls == 2);
            Player remote = play.player;
            Fixture_DrawHandLod(&play, &remote, PLAYER_LIMB_L_HAND, &wrongSword, hand);
            Fixture_DrawHandLod(&play, &play.player, PLAYER_LIMB_R_HAND, &wrongSword, hand);
            REQUIRE(fireSwordDrawCalls == 2);
            play.player.actor.scale.y = -0.01f;
            Fixture_DrawHandLod(&play, &play.player, PLAYER_LIMB_L_HAND, &wrongSword, hand);
            REQUIRE(fireSwordDrawCalls == 2);
        }
    }
    puts("PASS child/adult fire-sword capture of the final native/PAK hand, with hidden, remote and reflection guards");
}

static void CheckAdultSwordRendering() {
    PlayState play;
    BgTokiSwd sword;
    Reset(play, sword, true);
    const auto before = gSaveContext;
    BgTokiSwd_Init(&sword.actor, &play);
    sword.actor.parent = &play.player.actor;
    BgTokiSwd_Update(&sword.actor, &play);
    play.csCtx.state = CS_STATE_SKIPPABLE_EXEC;
    LinkAnimationHeader animation{};
    PlayerAgeProperties age{ &animation, nullptr };
    play.player.ageProperties = &age;
    func_808519EC(&play, &play.player, nullptr);
    REQUIRE(play.player.heldItemAction == PLAYER_IA_SWORD_CS);
    // Player_InitItemAction's engine boundary supplies the adult sword hand.
    Gfx* adultSwordHands[] = { &nativeSword, &nativeSword };
    play.player.leftHandDLists = adultSwordHands;
    play.player.leftHandType = PLAYER_MODELTYPE_LH_SWORD;
    replaceHandHook = true;
    Gfx* dl = &emptyHand;
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &nativeSword);
    Vec3s swordRot = { 0x1234, 0x2345, 0x3456 };
    Fixture_ApplyLateHandOverridesWithRot(&play, &play.player, PLAYER_LIMB_L_HAND, &dl, &swordRot);
    REQUIRE(swordRot.x == 0x1234 && swordRot.y == 0x2345 && swordRot.z == 0x3456);
    customMasterAsset = true;
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &customHandSword);
    pakActive = true;
    fixturePakEquipment = {
        { 0x50A0, &emptyHand }, { 0x5448, &wrongSword }, { 0x5458, &wrongSword }, { 0x5450, &pakSword }
    };
    for (u8 item : { ITEM_NONE, ITEM_SWORD_BGS, ITEM_SWORD_MASTER }) {
        gSaveContext.equips.buttonItems[0] = item;
        Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
        REQUIRE(dl == &pakHandSword && gSaveContext.equips.buttonItems[0] == item);
    }
    play.player.skelAnime.curFrame = 70;
    // The post-limb renderer must not layer Odolwa's sword over this weapon.
    Fixture_DrawHandLod(&play, &play.player, PLAYER_LIMB_L_HAND, &nativeSword, dl);
    REQUIRE(postSwordDrawCalls == 0);
    REQUIRE(fireSwordDrawCalls == 0);
    func_80851A50(&play, &play.player, nullptr);
    BgTokiSwd_Update(&sword.actor, &play);
    REQUIRE(sword.actor.draw != nullptr);
    REQUIRE(play.player.leftHandDLists == &gPlayerLeftHandClosedDLs[LINK_AGE_ADULT]);
    // The native insertion cue must also beat late PAK/custom sword overrides.
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &emptyHand && !PakLoader_UsedCombinedDL(true));
    Fixture_DrawHandLod(&play, &play.player, PLAYER_LIMB_L_HAND, &nativeSword, dl);
    REQUIRE(postSwordDrawCalls == 0); // Nor redraw a sword after the insertion.
    REQUIRE(fireSwordDrawCalls == 0);
    fixturePakEquipment.erase(0x50A0);
    Fixture_ApplyLateHandOverrides(&play, &play.player, PLAYER_LIMB_L_HAND, &dl);
    REQUIRE(dl == &emptyHand);
    gSaveContext.equips.buttonItems[0] = before.equips.buttonItems[0];
    CheckProgressionUnchanged(before);
    REQUIRE(memcmp(&before.equips, &gSaveContext.equips, sizeof(ItemEquips)) == 0);
    BgTokiSwd_Destroy(&sword.actor, &play);
    play.player.interactRangeActor = nullptr;
    Fixture_DrawHandLod(&play, &play.player, PLAYER_LIMB_L_HAND, &nativeSword, dl);
    REQUIRE(postSwordDrawCalls == 1); // Ordinary Odolwa equipment still draws.
}

static void CheckNativeTimeTravelHold() {
    for (bool adult : { false, true }) {
        PlayState play;
        BgTokiSwd sword;
        Reset(play, sword, adult);
        PlayerAgeProperties age{ nullptr, adult ? &adultArrivalAnimation : &childArrivalAnimation };
        play.player.ageProperties = &age;
        Player_StartMode_TimeTravel(&play, &play.player);
        REQUIRE(!BgTokiSwd_IsTimePedestalArrival(&play, &play.player));
        REQUIRE(play.player.av1.actionVar1 == 0 && play.player.av2.actionVar2 == 20);
        REQUIRE(play.player.skelAnime.endFrame == 0.0f);
        for (int tick = 1; tick <= 20; ++tick) {
            Player_Action_8084E9AC(&play.player, &play);
            REQUIRE(play.player.skelAnime.curFrame == 0.0f);
            REQUIRE(play.player.av2.actionVar2 == 20 - tick);
        }
        Player_Action_8084E9AC(&play.player, &play);
        REQUIRE(play.player.skelAnime.curFrame == 1.0f);
        SeedPedestalRoot(play.player);
        play.player.skelAnime.jointTable[0] = { 110, 2400, 620 };
        FlushPedestalMovement(play, play.player, false);
    }
}

enum class ArrivalCameraCase { Normal, NoSlot, OtherCamera, ReusedSlot, SceneTeardown };

static void CheckArrival(bool sourceAdult, bool rando, bool storySkipEnabled, u16 buttons, bool mismatchedScene = false,
                         ArrivalCameraCase cameraCase = ArrivalCameraCase::Normal) {
    PlayState play;
    BgTokiSwd sword;
    Reset(play, sword, sourceAdult, rando);
    skipStorySetting = storySkipEnabled;
    const auto before = gSaveContext;
    const auto returnPos = play.player.actor.world.pos;
    const auto returnYaw = play.player.actor.shape.rot.y;
    BgTokiSwd_Init(&sword.actor, &play);
    sword.actor.parent = &play.player.actor;
    BgTokiSwd_Update(&sword.actor, &play);
    play.csCtx.state = CS_STATE_SKIPPABLE_EXEC;
    LinkAnimationHeader animation{};
    PlayerAgeProperties departureAge{ &animation };
    play.player.ageProperties = &departureAge;
    func_808519EC(&play, &play.player, nullptr);
    CsCmdActorCue liveCue{};
    liveCue.action = 0xC;
    // Also exercise a lost cue, e.g. if the original action was cancelled.
    const bool animateFade = storySkipEnabled && !mismatchedScene;
    if (!mismatchedScene) {
        play.csCtx.linkAction = &liveCue;
    }
    const int lastFrame = storySkipEnabled ? 21 : sword.ageSwapFrame;
    for (int frame = 1; frame <= lastFrame; ++frame) {
        play.csCtx.frames = frame;
        play.state.input[0].press.button = play.state.input[0].cur.button = buttons;
        const int lastSample = sourceAdult ? 89 : 109;
        play.player.skelAnime.curFrame = frame < lastSample ? frame : lastSample;
        func_80851A50(&play, &play.player, nullptr);
        BgTokiSwd_Update(&sword.actor, &play);
        REQUIRE((sword.actor.draw != nullptr) == (sourceAdult ? frame >= 70 : frame < 87));
        REQUIRE(!play.envCtx.fillScreen); // No extra fill from this actor. The script owns the white-out.
        REQUIRE(play.transitionTrigger == (frame == lastFrame ? TRANS_TRIGGER_START : TRANS_TRIGGER_OFF));
    }
    REQUIRE(play.csCtx.state == CS_STATE_UNSKIPPABLE_EXEC && play.transitionType == TRANS_TYPE_FADE_WHITE);
    REQUIRE(gSaveContext.nextTransitionType == TRANS_TYPE_FADE_WHITE);
    if (animateFade) {
        // The script clock stops at the terminator. The active player cue keeps
        // sampling poses through the fade, just as it does at the Temple.
        auto& skel = play.player.skelAnime;
        SeedPedestalRoot(play.player);
        skel.animation = &departureAnimation;
        skel.playSpeed = 2.0f / 3.0f;
        skel.animLength = sourceAdult ? 90.0f : 110.0f;
        skel.endFrame = skel.animLength - 1.0f;
        const auto hand = BgTokiSwd_GetTimePedestalHandState(&play, &play.player);
        for (int frame = 22; frame <= 41; ++frame) {
            REQUIRE(play.csCtx.linkAction == &liveCue && play.csCtx.frames == 21);
            play.state.input[0].press.button = play.state.input[0].cur.button = buttons;
            func_80851A50(&play, &play.player, play.csCtx.linkAction);
            REQUIRE(skel.curFrame == frame);
            skel.jointTable[0] = skel.prevTransl;
            skel.jointTable[0].z += 10;
            FlushPedestalMovement(play, play.player, false);
            play.player.interactRangeActor = nullptr;
            BgTokiSwd_Update(&sword.actor, &play);
            REQUIRE(play.player.interactRangeActor == &sword.actor);
            REQUIRE(BgTokiSwd_GetTimePedestalHandState(&play, &play.player) == hand);
            REQUIRE(play.transitionTrigger == TRANS_TRIGGER_START && !play.envCtx.fillScreen);
            REQUIRE(memcmp(&gSaveContext.respawn[0].pos, &returnPos, sizeof(returnPos)) == 0);
        }
        play.csCtx.linkAction = nullptr;
    }
    // The first tick without a fresh pose must never undo the last root sample.
    SeedPedestalRoot(play.player);
    REQUIRE(play.csCtx.linkAction == nullptr);
    Player remotePlayer = play.player;
    FlushPedestalMovement(play, remotePlayer, false);
    PlayState otherRoom = play;
    ++otherRoom.roomCtx.curRoom.num;
    FlushPedestalMovement(otherRoom, otherRoom.player, false);
    FlushPedestalMovement(play, play.player, true);
    play.player.interactRangeActor = nullptr; // Cleared at the end of Player_UpdateCommon.
    FlushPedestalMovement(play, play.player, true);
    Fixture_PlayDestroyAgeHandoff(&play);
    gSaveContext.linkAge = play.linkAgeOnLoad;
    cutsceneAudioFlag = 1; // Cutscene engine owns this while the departure camera is live.
    play.state.running = false;
    play.playerRemoved = true;
    BgTokiSwd_Destroy(&sword.actor, &play);
    REQUIRE(sword.localCutscene == nullptr);
    REQUIRE(play.csCtx.state == CS_STATE_IDLE && play.csCtx.segment == nullptr && play.csCtx.linkAction == nullptr);
    REQUIRE(gSaveContext.cutsceneTrigger == 0 && gSaveContext.cutsceneIndex == 0);
    REQUIRE(cutsceneAudioFlag == 0);

    PlayState arrival{};
    gPlayState = &arrival;
    arrival.state.running = true;
    arrival.linkAgeOnLoad = gSaveContext.linkAge;
    arrival.sceneNum = SCENE_LOST_WOODS;
    arrival.roomCtx.curRoom.num = 10;
    arrival.player.actor.world.pos = gSaveContext.respawn[0].pos;
    arrival.player.yaw = arrival.player.actor.shape.rot.y = gSaveContext.respawn[0].yaw;
    arrival.player.leftHandType = PLAYER_MODELTYPE_LH_OPEN;
    PlayerAgeProperties age{ nullptr, LINK_IS_ADULT ? &adultArrivalAnimation : &childArrivalAnimation };
    arrival.player.ageProperties = &age;
    if (mismatchedScene)
        arrival.sceneNum++;
    // The input manager keeps held state, but consumes press edges every frame.
    arrival.state.input[0] = play.state.input[0];
    arrival.state.input[0].press.button = 0;
    if (buttons == 0xFFFF) {
        skipStorySetting = !storySkipEnabled; // Changing the setting during reload cannot change the chosen path.
    }
    Fixture_PlayerStartMode(&arrival, PLAYER_START_MODE_IDLE);
    REQUIRE(cameraCreates == 0); // Camera setup must wait until Play_Init finishes.
    if (mismatchedScene) {
        REQUIRE(arrival.player.actionFunc == Player_Action_80845CA4 && startModeHookCalls == 1);
        arrival.sceneNum = SCENE_LOST_WOODS;
        Fixture_PlayerStartMode(&arrival, PLAYER_START_MODE_IDLE);
        REQUIRE(arrival.player.actionFunc == Player_Action_80845CA4 && startModeHookCalls == 2);
        CheckProgressionUnchanged(before);
        return; // A reset or different entrance consumes the continuation instead of leaving it armed.
    }
    REQUIRE(startModeHookCalls == 0); // Never hit the native rando hook that relocates to Temple of Time.
    REQUIRE(normalSwordEquipCalls == 0);
    if (storySkipEnabled) {
        // Story Skip uses the Temple's idle start at the safe, zero-speed respawn.
        REQUIRE(arrival.player.skelAnime.animation == &idleAnimation);
        REQUIRE(!BgTokiSwd_IsTimePedestalArrival(&arrival, &arrival.player));
        REQUIRE(arrival.player.heldItemAction == PLAYER_IA_NONE);
        REQUIRE(BgTokiSwd_GetTimePedestalHandState(&arrival, &arrival.player) == BG_TOKI_SWD_HAND_UNCHANGED);
        arrival.transitionTrigger = TRANS_TRIGGER_END;
        for (int tick = 0; tick < 20; ++tick) {
            arrival.state.input[0].press.button = arrival.state.input[0].cur.button = buttons;
            REQUIRE(arrival.player.actionFunc == Player_Action_80845CA4 && arrival.player.av2.actionVar2 == tick - 20);
            arrival.player.actionFunc(&arrival.player, &arrival);
            REQUIRE(arrival.player.skelAnime.animation == &idleAnimation);
            REQUIRE(memcmp(&arrival.player.actor.world.pos, &returnPos, sizeof(returnPos)) == 0);
            REQUIRE(arrival.player.actor.shape.rot.y == returnYaw && arrival.player.yaw == returnYaw);
            REQUIRE(!arrival.envCtx.fillScreen && cameraCreates == 0 && !arrival.subCameraAllocated);
        }
        REQUIRE(arrival.player.actionFunc == Player_Action_Idle &&
                !(arrival.player.stateFlags1 & PLAYER_STATE1_IN_CUTSCENE));
        REQUIRE(memcmp(&before.equips, &gSaveContext.equips, sizeof(ItemEquips)) == 0);
        CheckProgressionUnchanged(before);
        Fixture_PlayerStartMode(&arrival, PLAYER_START_MODE_IDLE);
        REQUIRE(startModeHookCalls == 1); // The exact arrival is consumed once.
        return;
    }
    REQUIRE(arrival.player.actionFunc == Player_Action_8084E9AC);
    REQUIRE(arrival.player.skelAnime.animation == age.unk_A0);
    REQUIRE(arrival.player.av1.actionVar1 == 0 && arrival.player.av2.actionVar2 == 20);
    REQUIRE(arrival.player.skelAnime.endFrame == 0.0f);
    REQUIRE(fabsf(arrival.player.actor.world.pos.x + 716) < 0.01f);
    REQUIRE(fabsf(arrival.player.actor.world.pos.y + 62) < 0.01f);
    REQUIRE(fabsf(arrival.player.actor.world.pos.z + 2395) < 0.01f);
    REQUIRE(arrival.player.actor.shape.rot.y == -0x4000);
    REQUIRE(arrival.player.stateFlags1 & PLAYER_STATE1_IN_CUTSCENE);
    Player otherPlayer = arrival.player;
    BgTokiSwd_UpdateTimePedestalArrivalCamera(&arrival, &otherPlayer);
    REQUIRE(cameraCreates == 0); // Never acquire a camera for a remote/dummy player.
    if (LINK_IS_ADULT) {
        REQUIRE(arrival.player.heldItemAction == PLAYER_IA_SWORD_CS);
        pakActive = true;
        fixturePakEquipment = { { 0x5098, &emptyHand }, { 0x5450, &pakSword } };
        Gfx* dl = &emptyHand;
        Fixture_ApplyLateHandOverrides(&arrival, &arrival.player, PLAYER_LIMB_L_HAND, &dl);
        REQUIRE(dl == &pakHandSword);
    }
    // Inject a fresh edge on every update, including the first live update and
    // the entire native hold. Only animation completion may give back control.
    int tick = 0;
    const int lastTick = 20 + (int)arrival.player.skelAnime.animLength;
    auto updateArrival = [&]() {
        ++tick;
        arrival.state.input[0].press.button = arrival.state.input[0].cur.button = buttons;
        Player_Action_8084E9AC(&arrival.player, &arrival);
        REQUIRE(!arrival.envCtx.fillScreen);
        if (tick < lastTick) {
            REQUIRE(arrival.player.actionFunc == Player_Action_8084E9AC);
            REQUIRE(BgTokiSwd_IsTimePedestalArrival(&arrival, &arrival.player));
            REQUIRE(arrival.player.av2.actionVar2 == (tick < 20 ? 20 - tick : 0));
            REQUIRE(arrival.player.skelAnime.curFrame == (tick <= 20 ? 0 : tick - 20));
        } else {
            REQUIRE(arrival.player.actionFunc == Player_Action_Idle);
        }
    };
    failSubCamera = cameraCase == ArrivalCameraCase::NoSlot;
    if (cameraCase == ArrivalCameraCase::OtherCamera)
        arrival.activeCamera = 2;
    arrival.transitionTrigger = TRANS_TRIGGER_END;
    updateArrival();
    if (failSubCamera || cameraCase == ArrivalCameraCase::OtherCamera) {
        arrival.transitionTrigger = TRANS_TRIGGER_OFF;
        while (tick < lastTick) {
            updateArrival();
        }
        REQUIRE(cameraCreates == (failSubCamera ? 1 : 0)); // No repeated allocation or camera takeover.
        REQUIRE(!arrival.subCameraAllocated && cameraCopies == 0 && cameraClears == 0);
        REQUIRE(arrival.activeCamera == (failSubCamera ? CAM_ID_MAIN : 2));
        REQUIRE(memcmp(&arrival.player.actor.world.pos, &returnPos, sizeof(returnPos)) == 0);
        CheckProgressionUnchanged(before);
        return;
    }
    REQUIRE(cameraCreates == 1 && arrival.activeCamera == 1 && arrival.subCameraAllocated);
    REQUIRE(arrival.camera.status == CAM_STAT_WAIT && arrival.subCamera.status == CAM_STAT_ACTIVE);
    REQUIRE(arrival.subCamera.setting == CAM_SET_FREE0 && letterboxSize == 0x20);
    const Camera exitCamera = arrival.subCamera;
    // Both points must live near this transformed pedestal, not Temple of Time's origin.
    REQUIRE(fabsf(exitCamera.at.x + 736) < 250 && fabsf(exitCamera.at.z + 2395) < 250);
    REQUIRE(fabsf(exitCamera.eye.x + 736) < 250 && fabsf(exitCamera.eye.z + 2395) < 250);
    REQUIRE(exitCamera.eye.x < arrival.player.actor.world.pos.x); // In front of the incoming player.
    REQUIRE(exitCamera.eye.y > arrival.player.actor.world.pos.y);
    REQUIRE(exitCamera.eye.y < arrival.player.actor.world.pos.y + 20.0f); // Low Temple framing.
    arrival.player.actor.world.pos.x += 12.0f;
    updateArrival();
    // Hold the close shot while the native white fade is still revealing it.
    REQUIRE(cameraCreates == 1 && memcmp(&arrival.subCamera, &exitCamera, sizeof(Camera)) == 0);
    arrival.transitionTrigger = TRANS_TRIGGER_OFF;
    f32 lastEyeX = exitCamera.eye.x;
    for (int frame = 0; frame < 36; ++frame) {
        updateArrival();
        REQUIRE(arrival.subCamera.eye.x <= lastEyeX);
        lastEyeX = arrival.subCamera.eye.x;
    }
    REQUIRE(fabsf(lastEyeX - (exitCamera.eye.x - 22.0f)) < 0.01f);
    REQUIRE(fabsf(arrival.subCamera.eye.y - (exitCamera.eye.y + 8.0f)) < 0.01f);
    REQUIRE(memcmp(&arrival.subCamera.at, &exitCamera.at, sizeof(Vec3f)) == 0);
    REQUIRE(cameraCreates == 1);
    const Vec3f pulledBackEye = arrival.subCamera.eye;
    if (cameraCase == ArrivalCameraCase::ReusedSlot || cameraCase == ArrivalCameraCase::SceneTeardown) {
        if (cameraCase == ArrivalCameraCase::ReusedSlot) {
            arrival.subCamera.uid++; // Another camera has reused this slot.
        } else {
            arrival.state.running = false; // Player_Destroy calls this same cleanup.
        }
        REQUIRE(BgTokiSwd_EndTimePedestalArrival(&arrival, &arrival.player));
        REQUIRE(!BgTokiSwd_IsTimePedestalArrival(&arrival, &arrival.player));
        REQUIRE(cameraCopies == 0);
        REQUIRE(cameraClears == (cameraCase == ArrivalCameraCase::ReusedSlot ? 0 : 1));
        REQUIRE(arrival.activeCamera == (cameraCase == ArrivalCameraCase::ReusedSlot ? 1 : CAM_ID_MAIN));
        REQUIRE(!arrival.envCtx.fillScreen);
        REQUIRE(!BgTokiSwd_EndTimePedestalArrival(&arrival, &arrival.player)); // Cleanup is one-use.
        CheckProgressionUnchanged(before);
        return;
    }
    // Fresh animation samples still translate both the local player and remote actors.
    SeedPedestalRoot(arrival.player);
    arrival.player.skelAnime.jointTable[0] = { 110, 2400, 620 };
    FlushPedestalMovement(arrival, arrival.player, false);
    SeedPedestalRoot(otherPlayer);
    FlushPedestalMovement(arrival, otherPlayer, false);
    while (tick < lastTick) {
        updateArrival();
    }
    REQUIRE(arrival.player.actionFunc == Player_Action_Idle);
    REQUIRE(!(arrival.player.stateFlags1 & PLAYER_STATE1_IN_CUTSCENE));
    REQUIRE(arrival.player.heldItemAction == PLAYER_IA_NONE);
    REQUIRE(!BgTokiSwd_IsTimePedestalArrival(&arrival, &arrival.player));
    REQUIRE(arrival.activeCamera == CAM_ID_MAIN && !arrival.subCameraAllocated);
    REQUIRE(cameraCopies == 1 && cameraClears == 1 && letterboxSize == 0);
    REQUIRE(memcmp(&arrival.camera.at, &exitCamera.at, sizeof(Vec3f)) == 0);
    REQUIRE(memcmp(&arrival.camera.eye, &pulledBackEye, sizeof(Vec3f)) == 0);
    REQUIRE(arrival.csCtx.state == CS_STATE_IDLE);
    REQUIRE(memcmp(&arrival.player.actor.world.pos, &returnPos, sizeof(returnPos)) == 0);
    // Position restoration keeps the actor on the known safe floor point, but
    // completion must not twist the whole character back to the pre-swap yaw.
    REQUIRE(returnYaw != -0x4000);
    REQUIRE(arrival.player.actor.shape.rot.y == -0x4000 && arrival.player.yaw == -0x4000);
    CheckProgressionUnchanged(before);
    REQUIRE(memcmp(&before.equips, &gSaveContext.equips, sizeof(ItemEquips)) == 0);
    skipStorySetting = 0;
    Fixture_PlayerStartMode(&arrival, PLAYER_START_MODE_IDLE);
    REQUIRE(arrival.player.actionFunc == Player_Action_80845CA4 && startModeHookCalls == 1); // One use only.
}

static void CheckPedestalProximity() {
    for (bool adult : { false, true }) {
        for (s16 npcParams : { 0x7F23, 0x7E08 }) {
            for (int yaw = 0; yaw < 0x10000; yaw += 0x2000) {
                PlayState play;
                BgTokiSwd sword;
                Reset(play, sword, adult);
                BgTokiSwd_Init(&sword.actor, &play);
                facing = false; // Approach outside the stock actor's front wedge.
                sword.actor.xzDistToPlayer = 40.0f;
                sword.actor.yDistToPlayer = 7.0f;
                sword.actor.yawTowardsPlayer = yaw;
                play.player.actor.shape.rot.y = 0;
                Actor npc{};
                npc.id = ACTOR_EN_VIEWER;
                npc.params = npcParams;
                play.player.talkActor = &npc;
                play.player.stateFlags2 |= PLAYER_STATE2_CAN_ACCEPT_TALK_OFFER;
                BgTokiSwd_Update(&sword.actor, &play);
                REQUIRE(play.player.interactRangeActor == &sword.actor);
                REQUIRE(play.player.getItemId == GI_NONE);
                REQUIRE(play.player.talkActor == nullptr);
                REQUIRE(!(play.player.stateFlags2 & PLAYER_STATE2_CAN_ACCEPT_TALK_OFFER));
                Actor carry{};
                carry.yawTowardsPlayer = -0x8000;
                REQUIRE(!Actor_OfferGetItem(&carry, &play, GI_NONE, 50.0f, 10.0f));
                REQUIRE(play.player.interactRangeActor == &sword.actor);
                REQUIRE(!Fixture_TryTurnInPlace(&play, &play.player));
                REQUIRE(sword.actor.parent == nullptr);
                play.state.input[0].press.button = BTN_A;
                REQUIRE(Fixture_TryTurnInPlace(&play, &play.player));
                REQUIRE(sword.actor.parent == &play.player.actor);
                BgTokiSwd_Destroy(&sword.actor, &play);
            }
        }
    }
    for (int blocked = 0; blocked < 10; ++blocked) {
        PlayState play;
        BgTokiSwd sword;
        Reset(play, sword);
        BgTokiSwd_Init(&sword.actor, &play);
        if (blocked == 0)
            sword.actor.xzDistToPlayer = 110.0f;
        if (blocked == 1)
            sword.actor.yDistToPlayer = 50.0f;
        if (blocked == 2)
            play.player.stateFlags1 |= PLAYER_STATE1_JUMPING;
        if (blocked == 3)
            play.player.stateFlags1 |= PLAYER_STATE1_TALKING;
        if (blocked == 4)
            play.player.stateFlags1 |= PLAYER_STATE1_FIRST_PERSON;
        if (blocked == 5) { // Nearby ground is inside the old 40-unit vertical offer.
            play.player.actor.world.pos.y = play.player.actor.floorHeight = -96.0f;
            sword.actor.yDistToPlayer = -33.0f;
        }
        if (blocked == 6)
            play.player.actor.bgCheckFlags = 0;
        if (blocked == 7) { // Sloping bark below the flat top is not the interaction surface.
            play.player.actor.world.pos.y = play.player.actor.floorHeight = -64.0f;
            sword.actor.yDistToPlayer = -1.0f;
        }
        if (blocked == 8) { // A jump crossing the top's height must not offer the sword.
            play.player.actor.world.pos.y = -50.0f;
            sword.actor.yDistToPlayer = 13.0f;
        }
        if (blocked == 9)
            play.player.actor.floorBgId = 1;
        BgTokiSwd_Update(&sword.actor, &play);
        REQUIRE(play.player.interactRangeActor == nullptr);
        REQUIRE(play.player.getItemDirection == 0x6000);
        BgTokiSwd_Destroy(&sword.actor, &play);
    }
    for (int blocked = 0; blocked < 8; ++blocked) {
        PlayState play;
        BgTokiSwd sword;
        Reset(play, sword);
        BgTokiSwd_Init(&sword.actor, &play);
        BgTokiSwd_Update(&sword.actor, &play);
        play.state.input[0].press.button = BTN_A;
        if (blocked == 0)
            play.player.stateFlags1 |= PLAYER_STATE1_LOADING;
        if (blocked == 1)
            play.player.stateFlags1 |= PLAYER_STATE1_DEAD;
        if (blocked == 2)
            play.player.stateFlags1 |= PLAYER_STATE1_IN_CUTSCENE;
        if (blocked == 3)
            play.player.stateFlags1 |= PLAYER_STATE1_START_CHANGING_HELD_ITEM;
        if (blocked == 4)
            play.player.upperActionFunc = Player_UpperAction_ChangeHeldItem;
        if (blocked == 5)
            sword.actor.params = 0; // Native Temple sword keeps its action list.
        if (blocked == 6)
            play.player.getItemId = GI_RUPEE_BLUE;
        if (blocked == 7)
            play.player.interactRangeActor = nullptr;
        REQUIRE(!Fixture_TryTurnInPlace(&play, &play.player));
        REQUIRE(sword.actor.parent == nullptr);
        BgTokiSwd_Destroy(&sword.actor, &play);
    }
    puts("PASS stump-top offers, A while turning, talk priority, ground/slope/airborne and action guards");
}

static void CheckPedestalCollisionClearance() {
    // Hand-checked points on the authored Y=-56 cap: center, inward approaches,
    // and its west/east rims. Its radius is only 28-35 units around the sword.
    // The inherited 10-unit cylinder plus Link's 12-unit cylinder used to force
    // him out of the central 22 units and onto that narrow rim.
    const Vec3f topPoints[] = { { -736, -56, -2395 }, { -728, -56, -2395 }, { -752, -56, -2395 }, { -736, -56, -2379 },
                                { -736, -56, -2411 }, { -762, -56, -2395 }, { -708, -56, -2386 } };
    for (bool adult : { false, true }) {
        for (s16 params : { (s16)-1, (s16)0, (s16)0x4C56, (s16)0x4C58, (s16)BG_TOKI_SWD_TIME_PEDESTAL }) {
            for (const auto& point : topPoints) {
                PlayState play;
                BgTokiSwd sword;
                Reset(play, sword, adult, false, params);
                play.player.actor.world.pos = point;
                const float dx = point.x - sword.actor.world.pos.x;
                const float dz = point.z - sword.actor.world.pos.z;
                sword.actor.xzDistToPlayer = sqrtf(dx * dx + dz * dz);
                BgTokiSwd_Init(&sword.actor, &play);
                BgTokiSwd_Update(&sword.actor, &play);

                ColliderCylinder playerCollider{};
                Fixture_InitPlayerCollision(&play, &playerCollider);
                play.player.actor.colChkInfo.mass = 50;
                Collider_UpdateCylinder(&play.player.actor, &playerCollider);
                for (Collider* collider : registeredColliders) {
                    if (!CollisionCheck_Incompatible(collider, &playerCollider.base)) {
                        CollisionCheck_OC_CylVsCyl(&play, &play.colChkCtx, collider, &playerCollider.base);
                    }
                }

                const Vec3f shove = play.player.actor.colChkInfo.displacement;
                const float shoveDistance = sqrtf(shove.x * shove.x + shove.z * shove.z);
                if (params == BG_TOKI_SWD_TIME_PEDESTAL) {
                    REQUIRE(shoveDistance == 0.0f); // The custom sword cannot block stable footing.
                    REQUIRE(play.player.interactRangeActor == &sword.actor);
                } else {
                    // Native/other parameters retain their actual body collision.
                    const float expectedShove = fmaxf(22.0f - sword.actor.xzDistToPlayer, 0.0f);
                    REQUIRE(fabsf(shoveDistance - expectedShove) < 0.001f);
                }
                BgTokiSwd_Destroy(&sword.actor, &play);
            }
        }
    }
    puts("PASS custom stump center/approaches stay clear, both ages, stock pedestal retains native OC shove");
}

static void CheckPedestalSwordSource() {
    PlayState play;
    BgTokiSwd sword;
    Reset(play, sword);
    sword.actor.shape.rot = { 0x600, 15101, -0x900 };
    BgTokiSwd_Init(&sword.actor, &play);
    REQUIRE(!sword.actor.shape.rot.x && !sword.actor.shape.rot.z && sword.actor.shape.rot.y == 15101);
    pakActive = true;
    fixturePakEquipment = { { 0x5450, &pakSword } };
    firePedestalDraws = 0;
    BgTokiSwd_Draw(&sword.actor, &play);
    REQUIRE(drawnSword == &pakSword);
    REQUIRE(firePedestalDraws == 1);
    // The selected raw blade extends along +X in the supplied pack. Its tip
    // must end below the grip, not stand upward out of the stump.
    REQUIRE(sinf(restingSwordRotation) < -0.99f);
    REQUIRE(plantedTranslation.y == 0.0f && plantedTranslation.z == 0.0f);
    // The same weapon remains authoritative after adult insertion and while
    // the transition is running. Changing age must not select a different mesh.
    gSaveContext.linkAge = LINK_AGE_ADULT;
    BgTokiSwd_Draw(&sword.actor, &play);
    REQUIRE(drawnSword == &pakSword);
    pakActive = false;
    customMasterAsset = true;
    BgTokiSwd_Draw(&sword.actor, &play);
    REQUIRE(drawnSword == &customMasterSword);
    REQUIRE(plantedTranslation.y == 0.0f && plantedTranslation.z == 0.0f);
    // The raw adult Din alias has a marker, a single blade hash and END.
    customSwordCommands[0].words.w0 = (u32)G_MARKER << 24;
    customSwordCommands[2].words.w0 = (u32)G_DL_OTR_HASH << 24;
    customSwordCommands[3].words = { 0xB91A300A, 0xF55ED642 };
    customSwordCommands[4].words.w0 = (u32)G_ENDDL << 24;
    customSwordSize = sizeof(customSwordCommands);
    BgTokiSwd_Draw(&sword.actor, &play);
    REQUIRE(drawnSword == &customMasterSword && fabsf(cosf(restingSwordRotation)) < 0.00001f);
    REQUIRE(plantedTranslation.x == 0.0f && plantedTranslation.y == -271.0f && plantedTranslation.z == -13.0f);
    // A registration matrix, another blade, or an incomplete alias must not
    // acquire Din's raw offset. Hand selection stays independent of this fit.
    customSwordCommands[0].words.w0 = (u32)G_MTX_OTR << 24;
    BgTokiSwd_Draw(&sword.actor, &play);
    REQUIRE(plantedTranslation.y == 0.0f && plantedTranslation.z == 0.0f);
    customSwordCommands[0].words.w0 = (u32)G_MARKER << 24;
    customSwordCommands[3].words.w1++;
    BgTokiSwd_Draw(&sword.actor, &play);
    REQUIRE(plantedTranslation.y == 0.0f && plantedTranslation.z == 0.0f);
    customSwordCommands[3].words.w1--;
    customSwordSize -= sizeof(Gfx);
    BgTokiSwd_Draw(&sword.actor, &play);
    REQUIRE(plantedTranslation.y == 0.0f && plantedTranslation.z == 0.0f);
    altAssetsSetting = false;
    firePedestalDraws = 0;
    BgTokiSwd_Draw(&sword.actor, &play);
    REQUIRE(drawnSword == object_toki_objects_DL_001BD0);
    pakActive = true;
    sword.actor.params = 0;
    BgTokiSwd_Draw(&sword.actor, &play);
    REQUIRE(drawnSword == object_toki_objects_DL_001BD0); // Stock actor is unaffected.
    REQUIRE(firePedestalDraws == 0);
    BgTokiSwd_Destroy(&sword.actor, &play);
    Reset(play, sword, false, false, 0);
    sword.actor.shape.rot = { 0x600, 15101, -0x900 };
    BgTokiSwd_Init(&sword.actor, &play);
    REQUIRE(sword.actor.shape.rot.x == 0x600 && sword.actor.shape.rot.z == -0x900);
    BgTokiSwd_Destroy(&sword.actor, &play);
    puts("PASS upright local placement, direct Din axis, PAK, matrix, unknown and stock fallbacks");
}

static void CheckPedestalButtons() {
    for (bool adult : { false, true }) {
        for (bool rando : { false, true }) {
            CheckArrival(adult, rando, false, 0, true);
            CheckArrival(adult, rando, true, 0, true);
            for (u16 buttons : { 0, BTN_A, BTN_B, BTN_START, 0xFFFF }) {
                for (int setting : { -1, 0, 1 }) {
                    CheckStorySkipSetting(adult, rando, setting, buttons);
                }
                CheckArrival(adult, rando, false, buttons);
                CheckArrival(adult, rando, true, buttons);
            }
        }
    }
    puts("PASS both ages ignore A, B, Start and all buttons through departure, native hold and full arrival");
    puts("PASS Story Skip lands idle with no sword reveal and preserves room, position, equipment and progression");
}

int main(int argc, char** argv) {
    if (argc > 1 && strcmp(argv[1], "buttons") == 0) {
        CheckPedestalButtons();
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "pedestal_model") == 0) {
        CheckPedestalSwordSource();
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "proximity") == 0) {
        CheckPedestalProximity();
        CheckPedestalCollisionClearance();
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "arrival") == 0) {
        CheckArrival(false, true, false, 0);
        CheckArrival(false, true, true, 0);
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "render") == 0) {
        CheckFireSwordHandLod();
        CheckChildSwordRendering();
        CheckAdultSwordRendering();
        puts("PASS child/adult handoffs, late overrides, alternate assets and Pak Master Sword selection");
        return 0;
    }
    CheckPedestalButtons();
    CheckPedestalProximity();
    CheckPedestalCollisionClearance();
    CheckPedestalSwordSource();
    CheckFireSwordHandLod();
    CheckChildSwordRendering();
    CheckChildRootMovement();
    CheckAdultSwordRendering();
    puts("PASS child/adult handoffs, late overrides, alternate assets and Pak Master Sword selection");
    CheckNativeTimeTravelHold();
    for (bool sourceAdult : { false, true }) {
        for (ArrivalCameraCase cameraCase : { ArrivalCameraCase::NoSlot, ArrivalCameraCase::OtherCamera,
                                              ArrivalCameraCase::ReusedSlot, ArrivalCameraCase::SceneTeardown }) {
            CheckArrival(sourceAdult, false, false, 0xFFFF, false, cameraCase);
        }
    }
    puts("PASS fixed exit camera, one-use local return, unavailable/reused cameras and teardown");
    PlayState play;
    BgTokiSwd sword;
    // A decorative pedestal must not edit the player's equipment on scene load.
    Reset(play, sword, false, true);
    gSaveContext.equips.buttonItems[0] = ITEM_SWORD_KOKIRI;
    auto before = gSaveContext;
    BgTokiSwd_Init(&sword.actor, &play);
    REQUIRE(memcmp(&before, &gSaveContext, sizeof(before)) == 0);
    REQUIRE(play.player.currentSwordItemId == ITEM_SWORD_KOKIRI);
    puts("PASS time pedestal init preserves save and player equipment");
    CheckPostRespawnEmptyB();
    CheckSavedAdultWithoutSword();
    CheckResetDuringCutscene();
    CheckInterruptedCeremony();
    CheckExtendedHandoff();
    for (bool adult : { false, true }) {
        for (bool rando : { false, true }) {
            RunInteraction(adult, rando);
            RunInteraction(adult, rando, true);
            RunInteraction(adult, rando, false, 0x1A9);
        }
    }
    puts("PASS native camera and animation, both ages, no progression, local return, early-end recovery");
    CheckRepeatedOwnedLoadouts();
    CheckStockAndInactivePaths();
    CheckRejectedScripts();
    puts("PASS repeated owned loadouts, extended weapons, stock behavior and bounded script validation");
    return 0;
}
