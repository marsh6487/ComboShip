#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "z_en_bom.h"
#include "combo/gameplay/banjo/BanjoMask.h"
#include "combo/gameplay/banjo/BanjoSfx.h"

void EnBom_Move(EnBom* egg, PlayState* play);

#ifdef MM_BUILD_DLL
#include "2s2h/GameInteractor/GameInteractor.h"
#include "overlays/actors/ovl_En_Clear_Tag/z_en_clear_tag.h"
#define EGG_CATEGORY ACTORCAT_EXPLOSIVES
#define LIST_FIRST(list) ((list)->first)
#define EGG_SPEED(actor) ((actor).speed)
#define EGG_OWNER "mm"
#define EGG_WATER_DEPTH(actor) ((actor).depthInWater)
#define MoveEggActor Actor_MoveWithGravity
#define BANJO_EGG_SPAWN_SPARKLE EffectSsKirakira_SpawnDispersed
typedef s32 ActorSpawnParams;
typedef s32 ActorParentResult;
typedef MatrixMode FixtureMatrixMode;
#else
#include <libultraship/bridge/consolevariablebridge.h>
#include "overlays/effects/ovl_Effect_Ss_Dead_Sound/z_eff_ss_dead_sound.h"
#define EGG_CATEGORY ACTORCAT_EXPLOSIVE
#define LIST_FIRST(list) ((list)->head)
#define EGG_SPEED(actor) ((actor).speedXZ)
#define EGG_OWNER "oot"
#define EGG_WATER_DEPTH(actor) ((actor).yDistToWater)
#define MoveEggActor Actor_MoveXZGravity
#define BANJO_EGG_SPAWN_SPARKLE EffectSsKiraKira_SpawnDispersed
typedef s16 ActorSpawnParams;
typedef u32 ActorParentResult;
typedef u8 FixtureMatrixMode;
#endif

static EnBom sEgg;
static unsigned sSpawns;
static unsigned sErrors;
static unsigned sBounceCues;
static unsigned sEggSplashCues;
static unsigned sBombTouchCues;
static unsigned sBombUnexplosionCues;
static unsigned sMovementSteps;
static float sWallFraction = -1.0f;
static bool sAllowMoreEggs;
static bool sActorPoolFull;
static bool sEggModelAvailable;
static Mtx sDrawMatrix;
static unsigned sSparkles;
static unsigned sBillboardRotations;
static float sBillboardScale;
static EffectSs sInsertedEffects[24];
static unsigned sEffectCount;
#ifdef MM_BUILD_DLL
static CollisionPoly sFlatFloor;
static RegEditor sRegEditor;
RegEditor* gRegEditor = &sRegEditor;
static const f32 enBomScales[] = { 0.01f, 0.03f };
static unsigned sWaterRipples;
static unsigned sWaterSplashes;
static unsigned sWaterSmoke;
#else
static GameInfo sGameInfo;
GameInfo* gGameInfo = &sGameInfo;
#endif

FILE* Nei_OpenCrossoverFile(const char* path) {
    return fopen(path, "rb");
}

static void* EggAllocateGraphics(GraphicsContext* gfx, size_t bytes) {
    gfx->polyOpa.d = (Gfx*)((uint8_t*)gfx->polyOpa.d - ALIGN16(bytes));
    return gfx->polyOpa.d;
}

void gSPVertex(Gfx* packet, uintptr_t vertices, int count, int start) {
    __gSPVertex(packet, vertices, count, start);
}

void EffectSs_Insert(PlayState* play, EffectSs* effect) {
    (void)play;
    assert(sEffectCount < ARRAY_COUNT(sInsertedEffects));
    sInsertedEffects[sEffectCount++] = *effect;
}

void Matrix_Push(void) {}
void Matrix_Pop(void) {}
void Matrix_Put(MtxF* matrix) { (void)matrix; }
void Matrix_Translate(f32 x, f32 y, f32 z, FixtureMatrixMode mode) {
    assert(isfinite(x) && isfinite(y) && isfinite(z) && mode == MTXMODE_NEW);
}
void Matrix_ReplaceRotation(MtxF* matrix) {
    assert(matrix != NULL);
    sBillboardRotations++;
}
void Matrix_RotateZYX(s16 x, s16 y, s16 z, FixtureMatrixMode mode) {
    (void)z;
    assert(x == 0 && y == 0 && mode == MTXMODE_APPLY);
}
void Matrix_Scale(f32 x, f32 y, f32 z, FixtureMatrixMode mode) {
    assert(isfinite(x) && isfinite(y) && isfinite(z) && mode == MTXMODE_APPLY);
    sBillboardScale = x;
}

void BANJO_EGG_SPAWN_SPARKLE(PlayState* play, Vec3f* pos, Vec3f* velocity, Vec3f* accel, Color_RGBA8* core,
                            Color_RGBA8* glow, s16 scale, s32 life) {
    assert(pos->y == 24.0f && velocity->y < 0.0f && accel->y < 0.0f);
    assert(core->b > core->r && glow->b > glow->g && glow->g > glow->r && scale > 0 && life > 0);
    ++sSparkles;
}

// Record the shared renderer's real display commands without opening a graphics frame.
static void EggSetupTranslucent(GraphicsContext* gfx) {
    gDPPipeSync(gfx->polyXlu.p++);
    gDPSetCycleType(gfx->polyXlu.p++, G_CYC_2CYCLE);
}

#undef OPEN_DISPS
#undef CLOSE_DISPS
#define OPEN_DISPS(gfx) GraphicsContext* __gfxCtx = (gfx)
#define CLOSE_DISPS(gfx) (void)(gfx)
#define BANJO_EGG_RESOURCE_OWNER EGG_OWNER
#define BANJO_EGG_FIRST(play) LIST_FIRST(&(play)->actorCtx.actorLists[EGG_CATEGORY])
#define BANJO_EGG_SETUP_OPA(gfx) gDPPipeSync((gfx)->polyOpa.p++)
#define BANJO_EGG_SETUP_XLU(gfx) EggSetupTranslucent(gfx)
#define BANJO_EGG_FINALIZE_MATRIX(gfx) (&sDrawMatrix)
#define BANJO_EGG_ALLOC_GFX(gfx, size) EggAllocateGraphics(gfx, size)
#include "combo/gameplay/banjo/BanjoEggDraw.inc"

int ResourceMgr_IsGiModelAvailableForGame(const char* game, const char* path) {
    assert(strcmp(game, EGG_OWNER) == 0);
    assert(strcmp(path, "__OTR__objects/object_banjo_grenade_egg/gBanjoGrenadeEggDL") == 0);
    return sEggModelAvailable;
}

static void UpdateActor(Actor* actor, PlayState* play) {
    (void)actor;
    (void)play;
}

float Math_SinS(s16 angle) {
    return sinf(angle * (3.14159265359f / 32768.0f));
}

float Math_CosS(s16 angle) {
    return cosf(angle * (3.14159265359f / 32768.0f));
}

void BanjoSfx_Play(BanjoSfxCue cue) {
    if (cue == BANJO_SFX_EGG_BOUNCE) {
        sBounceCues++;
    } else {
        assert(cue == BANJO_SFX_EGG_SPLASH);
        sEggSplashCues++;
    }
}

// Integrate the requested movement for one unscaled tick with gravity disabled.
void MoveEggActor(Actor* actor) {
    assert(actor == &sEgg.actor && actor->gravity == 0.0f);
    actor->world.pos.x += Math_SinS(actor->world.rot.y) * EGG_SPEED(*actor);
    actor->world.pos.z += Math_CosS(actor->world.rot.y) * EGG_SPEED(*actor);
    actor->world.pos.y += actor->velocity.y;
    sMovementSteps++;
}

ActorParentResult Actor_HasParent(Actor* actor, PlayState* play) {
    (void)play;
    return actor->parent != NULL;
}

ActorParentResult Actor_HasNoParent(Actor* actor, PlayState* play) {
    assert(false);
    return !Actor_HasParent(actor, play);
}

s32 Math_StepToF(f32* value, f32 target, f32 step) {
    f32 delta = target - *value;
    *value += copysignf(fminf(step, fabsf(delta)), delta);
    return *value == target;
}

s32 BgCheck_EntityLineTest1(CollisionContext* colCtx, Vec3f* from, Vec3f* to, Vec3f* hit,
                            CollisionPoly** poly, s32 walls, s32 floor, s32 ceiling, s32 oneFace, s32* bgId) {
    (void)colCtx;
    (void)poly;
    (void)bgId;
    assert(walls && !floor && !ceiling && !oneFace);
    if (sWallFraction < 0.0f) {
        return false;
    }
    *hit = (Vec3f){ from->x + (to->x - from->x) * sWallFraction, from->y,
                    from->z + (to->z - from->z) * sWallFraction };
    return true;
}

Actor* Actor_Spawn(ActorContext* actorCtx, PlayState* play, s16 id, f32 x, f32 y, f32 z, s16 rotX, s16 yaw,
                   s16 rotZ, ActorSpawnParams params) {
#ifdef MM_BUILD_DLL
    if (id == ACTOR_EN_CLEAR_TAG) {
        assert(params == CLEAR_TAG_PARAMS(CLEAR_TAG_SMOKE));
        sWaterSmoke++;
        return NULL;
    }
#endif
    assert(actorCtx == &play->actorCtx && id == ACTOR_EN_BOM && rotX == 0 && rotZ == 0);
    if (sActorPoolFull) {
        return NULL;
    }
    memset(&sEgg, 0, sizeof(sEgg));
    sEgg.actor.id = id;
    sEgg.banjoEggSpawnParam = params;
    sEgg.actor.world.pos = (Vec3f){ x, y, z };
    sEgg.actor.world.rot.y = yaw;
    sEgg.actor.update = UpdateActor;
    sSpawns++;
    return &sEgg.actor;
}

void Actor_Kill(Actor* actor) {
    actor->update = NULL;
}

#ifdef MM_BUILD_DLL
SaveContext gSaveContext;

void EffectSsGRipple_Spawn(PlayState* play, Vec3f* pos, s16 radius, s16 radiusMax, s16 life) {
    assert(radius == 70 && radiusMax == 500);
    sWaterRipples++;
}

void EffectSsGSplash_Spawn(PlayState* play, Vec3f* pos, Color_RGBA8* primColor, Color_RGBA8* envColor,
                          s16 type, s16 scale) {
    assert(type == 1 && scale == 500);
    sWaterSplashes++;
}

void SoundSource_PlaySfxAtFixedWorldPos(PlayState* play, Vec3f* pos, u32 duration, u16 id) {
    assert(id == NA_SE_IT_BOMB_UNEXPLOSION && duration == 30);
    sBombUnexplosionCues++;
}

FloorType SurfaceType_GetFloorType(CollisionContext* colCtx, CollisionPoly* poly, s32 bgId) {
    assert(colCtx != NULL && poly == &sFlatFloor && bgId == BGCHECK_SCENE);
    return FLOOR_TYPE_0;
}

FloorEffect SurfaceType_GetFloorEffect(CollisionContext* colCtx, CollisionPoly* poly, s32 bgId) {
    assert(colCtx != NULL && poly == &sFlatFloor && bgId == BGCHECK_SCENE);
    return FLOOR_EFFECT_0;
}

void Actor_GetSlopeDirection(CollisionPoly* poly, Vec3f* normal, s16* yaw) {
    assert(poly == &sFlatFloor);
    *normal = (Vec3f){ 0.0f, 1.0f, 0.0f };
    *yaw = 0;
}

void Math_ApproachF(f32* value, f32 target, f32 fraction, f32 step) {
    assert(fraction == 1.0f);
    Math_StepToF(value, target, step);
}

// The native actor also links its held-bomb and other floor branches.
void Math_ApproachS(s16* value, s16 target, s16 scale, s16 step) {
    assert(false);
}

s32 Math_ScaledStepToS(s16* value, s16 target, s16 step) {
    assert(false);
    return false;
}

s16 Math_Atan2S_XY(f32 x, f32 y) {
    assert(false);
    return 0;
}

void Math_Vec3s_ToVec3f(Vec3f* dest, Vec3s* src) {
    assert(false);
}

void Math_Vec3f_ToVec3s(Vec3s* dest, Vec3f* src) {
    assert(false);
}

s32 Actor_OfferCarry(Actor* actor, PlayState* play) {
    assert(false);
    return false;
}

void Actor_PlaySfx(Actor* actor, u16 id) {
    assert(id == NA_SE_EV_BOMB_DROP_WATER);
    sBombTouchCues++;
}

bool GameInteractor_Should(GIVanillaBehavior flag, uint32_t result, ...) {
    assert(flag == VB_LIMIT_EXPLOSIVES);
    return result && !sAllowMoreEggs;
}

void Audio_PlaySfx(u16 id) {
    assert(id == NA_SE_SY_ERROR);
    sErrors++;
}
#else
void EffectSsDeadSound_SpawnStationary(PlayState* play, Vec3f* pos, u16 id, s16 lowerPriority, s16 repeatMode,
                                      s32 life) {
    assert(id == NA_SE_IT_BOMB_UNEXPLOSION && life == 10);
    sBombUnexplosionCues++;
}

void Actor_OfferCarry(Actor* actor, PlayState* play) {
    assert(false);
}

void Audio_PlayActorSound2(Actor* actor, u16 id) {
    assert(id == NA_SE_EV_BOMB_DROP_WATER);
    sBombTouchCues++;
}

void Actor_PlaySfx_SurfaceBomb(PlayState* play, Actor* actor) {
    assert(false);
}

int32_t CVarGetInteger(const char* name, int32_t defaultValue) {
    assert(strstr(name, "RemoveExplosiveLimit") != NULL && defaultValue == 0);
    return sAllowMoreEggs;
}

void Sfx_PlaySfxCentered(u16 id) {
    assert(id == NA_SE_SY_ERROR);
    sErrors++;
}
#endif

static void CheckPosition(float x, float y, float z, s16 yaw) {
    assert(fabsf(sEgg.actor.world.pos.x - x) < 0.001f);
    assert(fabsf(sEgg.actor.world.pos.y - y) < 0.001f);
    assert(fabsf(sEgg.actor.world.pos.z - z) < 0.001f);
    assert(sEgg.actor.world.rot.y == yaw);
}

static void CheckForwardMovement(PlayState* play) {
    for (unsigned tick = 1; tick <= 2; tick++) {
        EnBom_Move(&sEgg, play);
        CheckPosition(17.25f, 47.0f + tick * 0.6f, 59.75f + tick * 15.0f, 0);
        assert(EGG_SPEED(sEgg.actor) == 15.0f && sMovementSteps == tick && sBounceCues == 0);
    }
}

static void CheckRearBounces(PlayState* play) {
    sMovementSteps = 0;
    sEgg.actor.bgCheckFlags = BGCHECKFLAG_WALL;
    sEgg.actor.wallYaw = 0x4000;
    EnBom_Move(&sEgg, play);
    CheckPosition(11.82f, 45.0f, 30.0f, 0x4000);
    assert(!(sEgg.actor.bgCheckFlags & BGCHECKFLAG_WALL) && sMovementSteps == 2 && sBounceCues == 1);

    EGG_SPEED(sEgg.actor) = 2.0f;
    sEgg.actor.velocity.y = -8.0f;
    sEgg.actor.bgCheckFlags = BGCHECKFLAG_GROUND | BGCHECKFLAG_GROUND_TOUCH;
#ifdef MM_BUILD_DLL
    sEgg.actor.floorPoly = &sFlatFloor;
    sEgg.actor.floorBgId = BGCHECK_SCENE;
#endif
    EnBom_Move(&sEgg, play);
    assert(fabsf(sEgg.actor.velocity.y - 2.4f) < 0.001f);
    assert(fabsf(sEgg.actor.world.pos.y - 47.4f) < 0.001f);
    assert(sMovementSteps == 3 && sBounceCues == 2);
#ifdef MM_BUILD_DLL
    assert(!(sEgg.actor.bgCheckFlags & BGCHECKFLAG_GROUND));
#else
    assert(!(sEgg.actor.bgCheckFlags & BGCHECKFLAG_GROUND_TOUCH));
#endif
}

// Supply the collision result that the host reports just before the actor handles water.
static void UpdateBombInWater(EnBom* this, PlayState* play, f32 depth) {
    Actor* thisx = &this->actor;
    EGG_WATER_DEPTH(*thisx) = depth;
    if (depth < 0.0f) {
        thisx->bgCheckFlags &= ~(BGCHECKFLAG_WATER | BGCHECKFLAG_WATER_TOUCH);
    } else if (!(thisx->bgCheckFlags & BGCHECKFLAG_WATER)) {
        thisx->bgCheckFlags |= BGCHECKFLAG_WATER | BGCHECKFLAG_WATER_TOUCH;
    }
#include "native_bomb_water.inc"
}

static void CheckExtinguished(EnBom* bomb) {
#ifdef MM_BUILD_DLL
    assert(bomb->unk_1FC == 10 && bomb->actor.velocity.y == -2.0f && bomb->actor.gravity == -0.5f);
    assert(sWaterRipples == 2 * sWaterSplashes && sWaterSmoke == sWaterSplashes);
#else
    assert(bomb->actor.update == NULL);
#endif
}

static void CheckShallowToDeepWater(PlayState* play) {
    EnBom egg = { 0 };
    egg.actor.update = UpdateActor;
    egg.actor.scale.x = 0.01f;
    egg.banjoEggSpawnParam = BOMB_SPAWN_BANJO_FORWARD_EGG;

    UpdateBombInWater(&egg, play, -1.0f);
    assert(sEggSplashCues == 0);
    UpdateBombInWater(&egg, play, 1.0f);
    assert(sEggSplashCues == 1 && !(egg.actor.bgCheckFlags & BGCHECKFLAG_WATER_TOUCH));
    UpdateBombInWater(&egg, play, 9.0f);
    assert(sEggSplashCues == 1);
    UpdateBombInWater(&egg, play, 20.0f);
    CheckExtinguished(&egg);
    assert(sEggSplashCues == 1 && sBombUnexplosionCues == 0);
}

static void CheckEggReentryAndSeparateContacts(PlayState* play) {
    EnBom rear = { 0 };
    rear.actor.update = UpdateActor;
    rear.actor.scale.x = 0.01f;
    rear.banjoEggSpawnParam = BOMB_SPAWN_BANJO_EGG;
    EnBom forward = rear;
    forward.banjoEggSpawnParam = BOMB_SPAWN_BANJO_FORWARD_EGG;
    const unsigned startingCues = sEggSplashCues;

    UpdateBombInWater(&rear, play, 3.0f);
    UpdateBombInWater(&forward, play, 24.0f);
    CheckExtinguished(&forward);
    assert(sEggSplashCues == startingCues + 2);
    UpdateBombInWater(&rear, play, -1.0f);
    assert(sEggSplashCues == startingCues + 2);
    UpdateBombInWater(&rear, play, 8.0f);
    assert(sEggSplashCues == startingCues + 3);
}

static void CheckNormalBombInWater(PlayState* play, EnBom* bomb) {
    const unsigned startingTouchCues = sBombTouchCues;
    const unsigned startingDeepCues = sBombUnexplosionCues;
    const unsigned startingEggCues = sEggSplashCues;
    UpdateBombInWater(bomb, play, 1.0f);
    assert(sBombTouchCues == startingTouchCues + 1 && sBombUnexplosionCues == startingDeepCues);
    UpdateBombInWater(bomb, play, 20.0f);
    CheckExtinguished(bomb);
    assert(sBombTouchCues == startingTouchCues + 1 && sBombUnexplosionCues == startingDeepCues + 1);
    assert(sEggSplashCues == startingEggCues);
}

static void CheckWaterContacts(PlayState* play) {
    CheckShallowToDeepWater(play);
    CheckEggReentryAndSeparateContacts(play);
    EnBom bomb = { 0 };
    bomb.actor.update = UpdateActor;
    bomb.actor.scale.x = 0.01f;
    CheckNormalBombInWater(play, &bomb);
#ifdef MM_BUILD_DLL
    EnBom powderKeg = { 0 };
    powderKeg.actor.update = UpdateActor;
    powderKeg.actor.scale.x = 0.03f;
    powderKeg.isPowderKeg = 1;
    CheckNormalBombInWater(play, &powderKeg);
    assert(sWaterSplashes == 4);
#endif
}

static void CheckDraw(PlayState* play) {
    Gfx commands[32] = { 0 };
    static GraphicsContext gfx;
    gfx.polyOpa.p = commands;
    gfx.polyOpa.d = commands + ARRAY_COUNT(commands);
    play->state.gfxCtx = &gfx;

    sEggModelAvailable = false;
    assert(!BanjoEgg_Draw(play, &sEgg) && gfx.polyOpa.p == commands);

    sEggModelAvailable = true;
    assert(BanjoEgg_Draw(play, &sEgg));
    const char* path = NULL;
    for (Gfx* cmd = commands; cmd < gfx.polyOpa.p; ++cmd) {
        if ((cmd->words.w0 >> 24) == G_DL_OTR_FILEPATH) {
            assert(path == NULL);
            path = (const char*)cmd->words.w1;
        }
    }
#ifdef COMBO_BUILD
    const char expected[] = "__OTR__@" EGG_OWNER ":objects/object_banjo_grenade_egg/gBanjoGrenadeEggDL";
#else
    const char expected[] = "__OTR__objects/object_banjo_grenade_egg/gBanjoGrenadeEggDL";
#endif
    assert(path != NULL && strcmp(path, expected) == 0);
    play->state.gfxCtx = NULL;
}

static void CheckSparkles(PlayState* play) {
    EnBom egg = { 0 };
    egg.actor.world.pos.y = 20.0f;
    play->gameplayFrames = 1;
    BanjoEgg_UpdateSparkles(play, &egg);
    assert(sSparkles == 0);

    play->gameplayFrames = 2;
    BanjoEgg_UpdateSparkles(play, &egg);
    assert(sSparkles == 1);

    egg.actor.bgCheckFlags = BGCHECKFLAG_WATER;
    BanjoEgg_UpdateSparkles(play, &egg);
    assert(sSparkles == 1);
}

static const void* FirstSpriteTexture(Gfx* begin, Gfx* end) {
    for (Gfx* cmd = begin; cmd < end; cmd++) {
        if ((cmd->words.w0 >> 24) == G_SETTIMG) {
            return (const void*)cmd->words.w1;
        }
    }
    return NULL;
}

static void CheckCroppedBillboard(PlayState* play) {
    enum { WIDTH = 13, HEIGHT = 11 };
    // Cropped sprite rows can be narrower than the tile's aligned stride.
    static const uint8_t pixels[WIDTH * HEIGHT * 4];
    const BkSpriteFrame frame = { .width = WIDTH, .height = HEIGHT, .chunkCount = 1,
                                  .chunks = { { .width = WIDTH, .height = HEIGHT, .pixels = pixels } } };
    Gfx opaque[96] = { 0 };
    Gfx translucent[96] = { 0 };
    Gfx expected[4];
    gDPSetCycleType(&expected[0], G_CYC_1CYCLE);
    gDPSetRenderMode(&expected[1], G_RM_AA_ZB_XLU_SURF, G_RM_AA_ZB_XLU_SURF2);
    gDPSetCombineMode(&expected[2], G_CC_MODULATEIA_PRIM, G_CC_MODULATEIA_PRIM);
    gDPLoadTile(&expected[3], G_TX_LOADTILE, 0, 0, (WIDTH - 1) << G_TEXTURE_IMAGE_FRAC,
                (HEIGHT - 1) << G_TEXTURE_IMAGE_FRAC);

    static GraphicsContext gfx;
    play->state.gfxCtx = &gfx;
    for (unsigned bytesPerTexel = 2; bytesPerTexel <= 4; bytesPerTexel += 2) {
        BkSprite sprite = { .frameCount = 1, .bytesPerTexel = bytesPerTexel };
        gfx.polyOpa.p = opaque;
        gfx.polyOpa.d = opaque + ARRAY_COUNT(opaque);
        gfx.polyXlu.p = translucent;
        gfx.polyXlu.d = translucent + ARRAY_COUNT(translucent);
        BanjoEgg_DrawBillboard(play, &sprite, &frame, (Vec3f){ 0 }, 40.0f, 0, 128);
        assert(FirstSpriteTexture(translucent, gfx.polyXlu.p) == pixels);
        unsigned mode = 0;
        bool drew = false;
        for (const Gfx* command = translucent; command < gfx.polyXlu.p; ++command) {
            const unsigned opcode = command->words.w0 >> 24;
            if (opcode == G_SETTIMG) {
                assert((command->words.w0 & 0xFFF) + 1 == WIDTH);
                assert(((command->words.w0 >> 19) & 3) == (bytesPerTexel == 2 ? G_IM_SIZ_16b : G_IM_SIZ_32b));
            }
            for (unsigned i = 0; i < ARRAY_COUNT(expected); ++i) {
                if (command->words.w0 == expected[i].words.w0 && command->words.w1 == expected[i].words.w1) {
                    mode |= 1u << i;
                }
            }
            if (opcode == G_TRI2) {
                assert(mode == (1u << ARRAY_COUNT(expected)) - 1);
                drew = true;
            }
        }
        assert(drew);
    }
    play->state.gfxCtx = NULL;
    puts("PASS cropped RGBA16 and RGBA32 egg billboards use one texture with alpha blending");
}

static void CheckNativeArt(PlayState* play, const char* romPath) {
    assert(BanjoRom_Load(romPath));
    Gfx opaque[96] = { 0 };
    Gfx translucent[96] = { 0 };
    static GraphicsContext gfx;
    gfx.polyOpa.p = opaque;
    gfx.polyOpa.d = opaque + ARRAY_COUNT(opaque);
    gfx.polyXlu.d = translucent + ARRAY_COUNT(translucent);
    play->state.gfxCtx = &gfx;
    EnBom egg = { .banjoEggSpawnParam = BOMB_SPAWN_BANJO_FORWARD_EGG };

    const unsigned ages[] = { 0, 2, 20 };
    const unsigned frames[] = { 9, 8, 9 };
    float sizes[ARRAY_COUNT(ages)];
    for (unsigned i = 0; i < ARRAY_COUNT(ages); i++) {
        gfx.polyXlu.p = translucent;
        egg.banjoEggVisualTicks = ages[i];
        assert(BanjoEgg_Draw(play, &egg));
        assert(FirstSpriteTexture(translucent, gfx.polyXlu.p) == sBanjoEggSprite.frames[frames[i]].chunks[0].pixels);
        assert(gfx.polyOpa.p == opaque && sBillboardRotations == i + 1);
        sizes[i] = sBillboardScale;
    }
    assert(sizes[0] < sizes[1] && sizes[1] < sizes[2]);
    egg.banjoEggSpawnParam = BOMB_SPAWN_BANJO_EGG;
    egg.banjoEggVisualTicks = ages[1];
    gfx.polyXlu.p = translucent;
    assert(BanjoEgg_Draw(play, &egg) && sBillboardScale > sizes[1]);
    assert(FirstSpriteTexture(translucent, gfx.polyXlu.p) == sBanjoEggSprite.frames[8].chunks[0].pixels);

    R_UPDATE_RATE = 2;
    egg.banjoEggVisualTicks = 0;
    for (unsigned i = 0; i < 8; i++) {
        BanjoEgg_UpdateSparkles(play, &egg);
    }
    assert(sEffectCount > 3 && sEffectCount <= 8);
    unsigned colors = 0;
    for (unsigned i = 0; i < sEffectCount; i++) {
        EffectSs* effect = &sInsertedEffects[i];
        colors |= effect->gfx == &sBanjoEggSparkles[0] ? 1 : 2;
        assert(effect->life == BANJO_SPARKLE_TICKS && effect->actor == NULL);
        const float oldVelocity = effect->vec.y;
        effect->update(play, i, effect);
        assert(effect->vec.y < oldVelocity);
    }
    assert(colors == 3);
    egg.actor.bgCheckFlags = BGCHECKFLAG_WATER;
    unsigned before = sEffectCount;
    BanjoEgg_UpdateSparkles(play, &egg);
    assert(sEffectCount == before);

    assert(BanjoEgg_Shatter(play, &egg.actor) && sEffectCount == before + 5);
    assert(sBanjoEggshellMesh.triangleCount == 2);
    for (unsigned i = before; i < sEffectCount; i++) {
        const EffectSs* effect = &sInsertedEffects[i];
        assert(effect->life == BANJO_SHELL_TICKS && effect->vec.y >= 80.0f && effect->actor == NULL);
    }
    puts("PASS ROM-backed Blue Egg frame loop and sizes, billboard texture commands, both falling sparkles, and five shards");
}

int main(int argc, char** argv) {
    static PlayState play;
    static Player player;
    R_UPDATE_RATE = 3;
    EnBom bombs[3] = { 0 };
    ActorListEntry* list = &play.actorCtx.actorLists[EGG_CATEGORY];
    LIST_FIRST(list) = &bombs[0].actor;
    list->length = 3;
    for (unsigned i = 0; i < 3; ++i) {
        bombs[i].actor.id = ACTOR_EN_BOM;
        bombs[i].actor.update = UpdateActor;
        bombs[i].actor.next = i < 2 ? &bombs[i + 1].actor : NULL;
    }
    player.actor.world.pos = (Vec3f){ 10.0f, 20.0f, 30.0f };

    // A Bomb Bag and three active Link bombs are irrelevant to Kazooie's shot.
    assert(BanjoMask_LaunchEgg(&play, &player, BANJO_EGG_FORWARD));
    assert(sEgg.banjoEggSpawnParam == BOMB_SPAWN_BANJO_FORWARD_EGG);
    CheckPosition(17.25f, 47.0f, 59.75f, 0);
    assert(EGG_SPEED(sEgg.actor) == 15.0f && sEgg.actor.velocity.y == 0.6f);
    CheckForwardMovement(&play);

    // A wall between Banjo and the tip of the beak must still get a shot.
    sWallFraction = 0.5f;
    player.actor.shape.rot.y = 0x4000;
    assert(BanjoMask_LaunchEgg(&play, &player, BANJO_EGG_FORWARD));
    float fit = 0.5f - 8.0f / hypotf(29.75f, 7.25f);
    CheckPosition(10.0f + 29.75f * fit, 47.0f, 30.0f - 7.25f * fit, 0x4000);
    assert(EGG_SPEED(sEgg.actor) == 15.0f);

    sWallFraction = -1.0f;
    assert(BanjoMask_LaunchEgg(&play, &player, BANJO_EGG_REAR));
    assert(sEgg.banjoEggSpawnParam == BOMB_SPAWN_BANJO_EGG);
    CheckPosition(0.0f, 37.0f, 30.0f, -0x4000);
    assert(EGG_SPEED(sEgg.actor) == 7.0f && sEgg.actor.velocity.y == 4.0f);
    CheckRearBounces(&play);
    CheckDraw(&play);
    CheckSparkles(&play);

    for (unsigned i = 0; i < 3; ++i) {
        bombs[i].banjoEggSpawnParam = BOMB_SPAWN_BANJO_FORWARD_EGG;
    }
    assert(!BanjoMask_LaunchEgg(&play, &player, BANJO_EGG_FORWARD) && sSpawns == 3 && sErrors == 1);
    sAllowMoreEggs = true;
    assert(BanjoMask_LaunchEgg(&play, &player, BANJO_EGG_FORWARD) && sSpawns == 4);
    sActorPoolFull = true;
    assert(!BanjoMask_LaunchEgg(&play, &player, BANJO_EGG_FORWARD) && sSpawns == 4 && sErrors == 2);
    CheckWaterContacts(&play);
    if (argc == 2) {
        CheckNativeArt(&play, argv[1]);
    }
    CheckCroppedBillboard(&play);
    puts("PASS native Banjo egg travel, bounces, capacity, rendering, and water entry cues and extinguish effects");
}
