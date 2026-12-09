#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "z_en_bom.h"
#include "combo/gameplay/banjo/BanjoMask.h"

#ifdef MM_BUILD_DLL
#include "2s2h/GameInteractor/GameInteractor.h"
#define EGG_CATEGORY ACTORCAT_EXPLOSIVES
#define LIST_FIRST(list) ((list)->first)
#define EGG_SPEED(actor) ((actor).speed)
typedef s32 ActorSpawnParams;
#else
#include <libultraship/bridge/consolevariablebridge.h>
#define EGG_CATEGORY ACTORCAT_EXPLOSIVE
#define LIST_FIRST(list) ((list)->head)
#define EGG_SPEED(actor) ((actor).speedXZ)
typedef s16 ActorSpawnParams;
#endif

static EnBom sEgg;
static unsigned sSpawns;
static unsigned sErrors;
static float sWallFraction = -1.0f;
static bool sAllowMoreEggs;
static bool sActorPoolFull;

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

#ifdef MM_BUILD_DLL
bool GameInteractor_Should(GIVanillaBehavior flag, uint32_t result, ...) {
    assert(flag == VB_LIMIT_EXPLOSIVES);
    return result && !sAllowMoreEggs;
}

void Audio_PlaySfx(u16 id) {
    assert(id == NA_SE_SY_ERROR);
    sErrors++;
}
#else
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

int main(void) {
    static PlayState play;
    static Player player;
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

    for (unsigned i = 0; i < 3; ++i) {
        bombs[i].banjoEggSpawnParam = BOMB_SPAWN_BANJO_FORWARD_EGG;
    }
    assert(!BanjoMask_LaunchEgg(&play, &player, BANJO_EGG_FORWARD) && sSpawns == 3 && sErrors == 1);
    sAllowMoreEggs = true;
    assert(BanjoMask_LaunchEgg(&play, &player, BANJO_EGG_FORWARD) && sSpawns == 4);
    sActorPoolFull = true;
    assert(!BanjoMask_LaunchEgg(&play, &player, BANJO_EGG_FORWARD) && sSpawns == 4 && sErrors == 2);
    puts("PASS native Banjo egg launch from Kazooie's beak, obstruction, rear toss, and egg capacity");
}
