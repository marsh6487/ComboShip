#include "din_fire_fixture.h"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "overlays/actors/ovl_En_Blue_Fire/z_en_blue_fire.h"
#include "overlays/actors/ovl_En_Dnp/z_en_dnp.h"
#include "overlays/actors/ovl_En_Fish/z_en_fish.h"
#include "overlays/actors/ovl_En_Mushi2/z_en_mushi2.h"
#include "overlays/actors/ovl_En_Ot/z_en_ot.h"
#include "overlays/actors/ovl_En_Zoraegg/z_en_zoraegg.h"
#include "overlays/actors/ovl_Obj_Aqua/z_obj_aqua.h"
#include "overlays/actors/ovl_Obj_Ice_Poly/z_obj_ice_poly.h"

extern ActorProfile En_Blue_Fire_Profile;
static LightNode light;
static Collider* flameAttack;
static Actor* released;
static Actor alternateRelease;
static bool canSpawn;
static s16 requestedId;
static s32 requestedParams;
static s32 pours, sparks, catches;
static s32 switchFlag;
static s16 queuedCutscene = CS_ID_NONE;
static Color_RGBA8 D_80932378, D_8093237C;
Vec3f gZeroVec3f;

void func_80931A38(ObjIcePoly* ice, PlayState* state);
void func_80931E58(ObjIcePoly* ice, PlayState* state);
void func_80931EEC(ObjIcePoly* ice, PlayState* state);

bool GameInteractor_Should(GIVanillaBehavior behavior, uint32_t result, ...) {
    return result;
}

s32 Player_PosVsWallLineTest(PlayState* state, Player* owner, Vec3f* offset, CollisionPoly** wallPoly, s32* bgId,
                             Vec3f* position) {
    return false;
}

void Player_DecelerateToZero(Player* owner) {
}
bool func_8083249C(Player* owner) {
    return true;
}
void Player_StopCutscene(Player* owner) {
}
s32 Player_ActionHandler_13(Player* owner, PlayState* state) {
    return false;
}
void func_80839E74(Player* owner, PlayState* state) {
}
s32 PlayerAnimation_Update(PlayState* state, SkelAnime* skelAnime) {
    return false;
}
s32 PlayerAnimation_OnFrame(SkelAnime* skelAnime, f32 frame) {
    return frame == 76.0f;
}
typedef struct AnimSfxEntry AnimSfxEntry;
void Player_PlayAnimSfx(Player* owner, AnimSfxEntry* entries) {
}

void Player_UpdateBottleHeld(PlayState* state, Player* owner, ItemId item, PlayerItemAction action) {
    REQUIRE(item == ITEM_BOTTLE && action == PLAYER_IA_BOTTLE_EMPTY);
    ++pours;
    owner->heldItemId = item;
    owner->itemAction = action;
}

int MM_SoulCanSpawnNonEnemy(PlayState* state, int actorId, unsigned int params) {
    return true;
}
f32 Math_SinS(s16 angle) {
    return 0.0f;
}
f32 Math_CosS(s16 angle) {
    return 1.0f;
}
f32 Rand_ZeroOne(void) {
    return 0.5f;
}

Actor* Actor_Spawn(ActorContext* actors, PlayState* state, s16 id, f32 x, f32 y, f32 z, s16 rotX, s16 rotY, s16 rotZ,
                   s32 params) {
    if (id == ACTOR_EN_BLUE_FIRE && (params == BLUE_FIRE_SPARK || params == BLUE_FIRE_SMALL_SPARK)) {
        ++sparks;
        return NULL;
    }
    requestedId = id;
    requestedParams = params;
    if (!canSpawn) {
        return NULL;
    }
    if (id != ACTOR_EN_BLUE_FIRE) {
        return &alternateRelease;
    }
    REQUIRE(released == NULL);
    released = calloc(1, En_Blue_Fire_Profile.instanceSize);
    REQUIRE(released != NULL);
    released->id = id;
    released->params = params;
    released->world.pos = (Vec3f){ x, y, z };
    released->world.rot = (Vec3s){ rotX, rotY, rotZ };
    released->update = En_Blue_Fire_Profile.update;
    En_Blue_Fire_Profile.init(released, state);
    return released;
}

void Actor_SetScale(Actor* actor, f32 scale) {
    actor->scale = (Vec3f){ scale, scale, scale };
}
void Actor_SetFocus(Actor* actor, f32 height) {
}
void Actor_Kill(Actor* actor) {
    actor->update = NULL;
}
s32 Actor_HasParent(Actor* actor, PlayState* state) {
    return actor->parent != NULL;
}
s32 Actor_OfferGetItem(Actor* actor, PlayState* state, GetItemId item, f32 xzRange, f32 yRange) {
    REQUIRE(item == GI_MAX);
    ++catches;
    return true;
}
void Actor_MoveWithGravity(Actor* actor) {
    actor->world.pos.y += actor->gravity;
}
void Actor_UpdateBgCheckInfo(PlayState* state, Actor* actor, f32 wallHeight, f32 wallRadius, f32 ceilHeight,
                             u32 flags) {
    if (actor->world.pos.y <= 0.0f) {
        actor->world.pos.y = 0.0f;
        actor->bgCheckFlags |= BGCHECKFLAG_GROUND;
    }
}
void Actor_PlaySfx_Flagged2(Actor* actor, u16 id) {
}
s32 Math_StepToF(f32* value, f32 target, f32 step) {
    f32 delta = CLAMP(target - *value, -step, step);
    *value += delta;
    return *value == target;
}

void Lights_PointNoGlowSetInfo(LightInfo* info, s16 x, s16 y, s16 z, u8 r, u8 g, u8 b, s16 radius) {
}
void Lights_PointSetPosition(LightInfo* info, s16 x, s16 y, s16 z) {
}
void Lights_PointSetColorAndRadius(LightInfo* info, u8 r, u8 g, u8 b, s16 radius) {
}
LightNode* LightContext_InsertLight(PlayState* state, LightContext* context, LightInfo* info) {
    return &light;
}
void LightContext_RemoveLight(PlayState* state, LightContext* context, LightNode* node) {
}

s32 Collider_InitAndSetCylinder(PlayState* state, ColliderCylinder* dest, Actor* actor, ColliderCylinderInit* init) {
    dest->base.actor = actor;
    dest->base.atFlags = init->base.atFlags;
    dest->base.acFlags = init->base.acFlags;
    dest->base.colMaterial = init->base.colMaterial;
    dest->base.shape = init->base.shape;
    dest->elem.atDmgInfo.dmgFlags = init->elem.atDmgInfo.dmgFlags;
    dest->elem.atDmgInfo.damage = init->elem.atDmgInfo.damage;
    dest->elem.acDmgInfo.dmgFlags = init->elem.acDmgInfo.dmgFlags;
    dest->elem.atElemFlags = init->elem.atElemFlags;
    dest->elem.acElemFlags = init->elem.acElemFlags;
    dest->dim = init->dim;
    return true;
}
s32 Collider_DestroyCylinder(PlayState* state, ColliderCylinder* dest) {
    return true;
}
void Collider_UpdateCylinder(Actor* actor, ColliderCylinder* dest) {
    dest->dim.pos = (Vec3s){ actor->world.pos.x, actor->world.pos.y, actor->world.pos.z };
}
s32 CollisionCheck_SetAT(PlayState* state, CollisionCheckContext* context, Collider* collider) {
    if (collider->actor->id == ACTOR_EN_BLUE_FIRE) {
        flameAttack = collider;
    }
    return true;
}
s32 CollisionCheck_SetAC(PlayState* state, CollisionCheckContext* context, Collider* collider) {
    return true;
}
s32 CollisionCheck_SetOC(PlayState* state, CollisionCheckContext* context, Collider* collider) {
    return true;
}
s32 CollisionCheck_GetElementATDamage(Collider* at, ColliderElement* atElem, Collider* ac, ColliderElement* acElem) {
    return atElem->atDmgInfo.damage;
}
f32 CollisionCheck_GetDamageAndEffectOnElementAC(Collider* at, ColliderElement* atElem, Collider* ac,
                                                 ColliderElement* acElem, u32* effect) {
    REQUIRE(false); // Zero-damage fire registers heat without this damage calculation.
    return 0.0f;
}
f32 CollisionCheck_ApplyElementATDefense(f32 damage, ColliderElement* defender) {
    return damage;
}
void CollisionCheck_HitEffects(PlayState* state, Collider* at, ColliderElement* atElem, Collider* ac,
                               ColliderElement* acElem, Vec3f* hitPos) {
}
u32 DinFireSword_OriginalDamageFlags(PlayState* state, const ColliderElement* hitInfo) {
    return hitInfo->atDmgInfo.dmgFlags;
}

void CutsceneManager_Queue(s16 id) {
    queuedCutscene = id;
}
s16 CutsceneManager_IsNext(s16 id) {
    return id == queuedCutscene;
}
s16 CutsceneManager_StartWithPlayerCs(s16 id, Actor* actor) {
    return id;
}
s16 CutsceneManager_Stop(s16 id) {
    return id;
}
void Flags_SetSwitch(PlayState* state, s32 flag) {
    switchFlag = flag;
}
s32 Flags_GetSwitch(PlayState* state, s32 flag) {
    return flag == switchFlag;
}
Actor* SubS_FindActor(PlayState* state, Actor* actor, u8 category, s16 id) {
    return NULL;
}
void func_80931828(ObjIcePoly* ice, PlayState* state) {
}
void EffectSsKirakira_SpawnDispersed(PlayState* state, Vec3f* position, Vec3f* velocity, Vec3f* acceleration,
                                     Color_RGBA8* primary, Color_RGBA8* environment, s16 scale, s32 life) {
}
void func_800B0DE0(PlayState* state, Vec3f* position, Vec3f* velocity, Vec3f* acceleration, Color_RGBA8* primary,
                   Color_RGBA8* environment, s16 scale, s16 step) {
}

Gfx* Gfx_TwoTexScrollEx(GraphicsContext* ctx, s32 tile1, u32 x1, u32 y1, s32 width1, s32 height1, s32 tile2, u32 x2,
                        u32 y2, s32 width2, s32 height2, s32 stepX1, s32 stepY1, s32 stepX2, s32 stepY2) {
    return flame;
}
void gSPSegment(void* packet, int segment, uintptr_t target) {
    __gSPSegment((Gfx*)packet, segment, target);
}
s16 Camera_GetCamDirYaw(Camera* camera) {
    return 0;
}
void Matrix_RotateYS(s16 angle, MatrixMode mode) {
}

#include "blue_fire_native.inc"

static void Use(ItemId item) {
    player.heldItemId = item;
    player.itemAction = sItemItemActions[item];
    Player_Action_70(&player, &play);
}

int main(void) {
    Setup();
    play.sceneId = SCENE_KAJIYA;
    switchFlag = -1;
    player.leftHandWorld.pos = (Vec3f){ -70.0f, 3.0f, 21.0f };
    REQUIRE(sItemItemActions[ITEM_BLUE_FIRE] == PLAYER_IA_BOTTLE_BLUE_FIRE);
    REQUIRE(sItemItemActions[ITEM_BUG] == PLAYER_IA_BOTTLE_BUG);

    canSpawn = false;
    Use(ITEM_BLUE_FIRE);
    REQUIRE(requestedId == ACTOR_EN_BLUE_FIRE && requestedParams == BLUE_FIRE_RELEASED);
    REQUIRE(pours == 0 && player.heldItemId == ITEM_BLUE_FIRE);

    canSpawn = true;
    Use(ITEM_BUG);
    REQUIRE(requestedId == ACTOR_EN_MUSHI2 && pours == 1);
    Use(ITEM_BLUE_FIRE);
    REQUIRE(released != NULL && requestedId == ACTOR_EN_BLUE_FIRE && pours == 2);
    REQUIRE(player.heldItemId == ITEM_BOTTLE && En_Blue_Fire_Profile.objectId == GAMEPLAY_KEEP);
    while (released->update != NULL && flameAttack == NULL) {
        released->update(released, &play);
    }
    REQUIRE(flameAttack != NULL && sparks == 18);
    assets = alt = 0;
    En_Blue_Fire_Profile.draw(released, &play);
    REQUIRE(resourceQueries == 0);
    REQUIRE(HasColor(xlu, gfx.polyXlu.p, G_SETPRIMCOLOR, 0xAAFFFF));
    REQUIRE(HasColor(xlu, gfx.polyXlu.p, G_SETENVCOLOR, 0x0096FF));

    ObjIcePoly hearth = { 0 };
    hearth.actor.id = ACTOR_OBJ_ICE_POLY;
    hearth.actor.world.pos = (Vec3f){ -93.0f, 0.0f, 22.0f };
    hearth.actor.params = OBJICEPOLY_PARAMS(0x78, 1); // Z2_KAJIYA room 0 hearth placement
    hearth.actor.csId = 7;
    ObjIcePoly_Init(&hearth.actor, &play);
    REQUIRE(hearth.actionFunc == func_80931A38);
    REQUIRE((flameAttack->atFlags & AT_TYPE_ALL) == AT_TYPE_OTHER);
    REQUIRE(hearth.colliders2[0].base.acFlags & AC_TYPE_OTHER);
    CollisionCheck_AC_CylVsCyl(&play, &play.colChkCtx, flameAttack, &hearth.colliders2[0].base);
    REQUIRE(hearth.colliders2[0].base.ac == released);
    hearth.actionFunc(&hearth, &play);
    REQUIRE(hearth.actionFunc == func_80931E58 && queuedCutscene == hearth.actor.csId);
    hearth.actionFunc(&hearth, &play);
    REQUIRE(hearth.actionFunc == func_80931EEC);
    for (int frame = 0; frame < 40; ++frame) {
        hearth.actionFunc(&hearth, &play);
    }
    REQUIRE(switchFlag == 1);

    Actor* source = calloc(1, En_Blue_Fire_Profile.instanceSize);
    REQUIRE(source != NULL);
    source->params = BLUE_FIRE_SOURCE;
    En_Blue_Fire_Profile.init(source, &play);
    En_Blue_Fire_Profile.update(source, &play);
    REQUIRE(catches == 1);
    source->parent = &player.actor;
    En_Blue_Fire_Profile.update(source, &play);
    REQUIRE(source->parent == NULL && catches == 1);
    En_Blue_Fire_Profile.destroy(source, &play);
    En_Blue_Fire_Profile.destroy(released, &play);
    free(source);
    free(released);
    puts("PASS: MM Blue Fire pour, native bugs, Smithy hearth switch and refill flame");
    return 0;
}
