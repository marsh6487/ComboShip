#include "global.h"
#include "audio/PickupSfx.h"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "mods/nei_save.h"
#include "overlays/actors/ovl_En_Tanron5/z_en_tanron5.h"
#include "overlays/actors/ovl_Boss_02/z_boss_02.h"
#include <libultraship/bridge/consolevariablebridge.h>
#include "tests/test_require.h"
#include <string.h>

SaveContext gSaveContext;
u8 gItemSlots[77] = { [ITEM_MAGIC_BEANS] = SLOT_MAGIC_BEANS };
static PlayState play;
static Player player;
static NeiSaveData nei;
static u8 seedCapacity;
static int enabled, threeD, killed, given;
static u8 lastItem;
static bool customAudioAvailable;
static int ammoCues, nativePickupCues;
static f32 sGiantModeScaleFactor = 1.0f;

int32_t CVarGetInteger(const char* name, int32_t fallback) {
    if (!strcmp(name, "gCheats.DropsDontDie")) {
        return enabled;
    }
    if (!strcmp(name, "gEnhancements.Graphics.3DItemDrops")) {
        return threeD;
    }
    return fallback;
}
bool GameInteractor_Should(GIVanillaBehavior flag, uint32_t result, ...) {
    return result;
}
void Actor_Kill(Actor* actor) {
    actor->update = NULL;
    ++killed;
}
s32 Actor_HasParent(Actor* actor, PlayState* play) {
    return actor->parent != NULL;
}
s32 Actor_OfferGetItem(Actor* actor, PlayState* play, GetItemId id, f32 xz, f32 y) {
    return false;
}
NeiSaveData* Nei_Save(void) {
    return &nei;
}
u8 Nei_SlingshotCapacity(void) {
    return seedCapacity;
}
u8 Nei_SlingshotSeeds(void) {
    return nei.slingshotSeeds;
}
u8 Item_Give(PlayState* play, u8 item) {
    ++given;
    lastItem = item;
    if (item == ITEM_MAGIC_BEANS) {
        ++AMMO(ITEM_MAGIC_BEANS);
    }
    return item;
}
bool PickupSfx_TryPlay(PickupSfxCue cue) {
    if (cue == PICKUP_SFX_AMMO && customAudioAvailable) {
        ++ammoCues;
        return true;
    }
    return false;
}
bool PickupSfx_UsingMagicRefill(const PlayState* play) {
    return play != NULL && customAudioAvailable && lastItem == ITEM_MAGIC_JAR_BIG;
}
bool PickupSfx_TryPlayReceivedItem(const PlayState* play, int item, bool allowHighRupee) {
    if (item == ITEM_ARROWS_10) {
        return PickupSfx_TryPlay(PICKUP_SFX_AMMO);
    }
    return item == ITEM_MAGIC_JAR_BIG && PickupSfx_UsingMagicRefill(play);
}
bool PickupSfx_GiveRecoveryHeart(PlayState* play) {
    Item_Give(play, ITEM_RECOVERY_HEART);
    return false;
}
s32 Health_ChangeBy(PlayState* play, s16 amount) {
    return true;
}
void Audio_PlaySfx(u16 id) {
    if (id == NA_SE_SY_GET_ITEM) {
        ++nativePickupCues;
    }
}
void Flags_SetCollectible(PlayState* play, s32 flag) {
}
void Actor_SetScale(Actor* actor, f32 scale) {
    actor->scale = (Vec3f){ scale, scale, scale };
}
void Actor_MoveWithGravity(Actor* actor) {
}
void Actor_UpdateBgCheckInfo(PlayState* play, Actor* actor, f32 height, f32 wall, f32 ceiling, u32 flags) {
}
void Collider_UpdateCylinder(Actor* actor, ColliderCylinder* cylinder) {
}
s32 CollisionCheck_SetAC(PlayState* play, CollisionCheckContext* context, Collider* collider) {
    return true;
}
f32 Math_SmoothStepToF(f32* value, f32 target, f32 fraction, f32 step, f32 min) {
    *value = target;
    return 0;
}
s16 Math_SmoothStepToS(s16* value, s16 target, s16 scale, s16 step, s16 min) {
    *value = target;
    return 0;
}
f32 Math_SinS(s16 angle) {
    return sinf(angle * 3.14159265358979323846f / 32768);
}
f32 Math_CosS(s16 angle) {
    return cosf(angle * 3.14159265358979323846f / 32768);
}
f32 Rand_ZeroFloat(f32 scale) {
    return 0;
}
void Math_Vec3f_Copy(Vec3f* dest, Vec3f* src) {
    *dest = *src;
}
void EnTanron5_SpawnEffectSand(TwinmoldEffect* effect, Vec3f* pos, f32 scale) {
}
void func_800B8D50(PlayState* play, Actor* actor, f32 force, s16 yaw, f32 height, u32 damage) {
}
void func_800A6650(EnItem00* item, PlayState* play) {
}
void DummyActorUpdate(Actor* actor, PlayState* play) {
}

#include "drop_lifetime_production.inc"

static EnItem00 drop(s16 params, s16 timer) {
    killed = given = 0;
    EnItem00 item = { 0 };
    item.actor.params = params;
    item.actor.update = DummyActorUpdate;
    item.actor.xzDistToPlayer = 1000.0f;
    item.actor.floorHeight = 0;
    item.unk152 = timer;
    item.unk150 = 1;
    item.unk154 = 0.02f;
    item.getItemId = GI_NONE;
    item.actionFunc = func_800A640C;
    return item;
}

static void TestRegularDrops(void) {
    const s16 params[] = { ITEM00_RUPEE_GREEN, ITEM00_RECOVERY_HEART, ITEM00_MAGIC_JAR_SMALL, ITEM00_MAGIC_JAR_BIG,
                           ITEM00_BOMBS_A,     ITEM00_ARROWS_10,      ITEM00_DEKU_NUTS_1 };
    for (threeD = 0; threeD <= 1; ++threeD) {
        for (size_t type = 0; type < ARRAY_COUNT(params); ++type) {
            enabled = 0;
            EnItem00 item = drop(params[type], 3);
            for (int frame = 0; frame < 3; ++frame) {
                EnItem00_Update(&item.actor, &play);
            }
            REQUIRE(killed == 1 && item.actor.update == NULL);
            enabled = 1;
            item = drop(params[type], 220);
            for (int frame = 0; frame < 1000; ++frame) {
                EnItem00_Update(&item.actor, &play);
            }
            REQUIRE(killed == 0 && item.unk152 == 220 && item.unk14E == 0);
            // Enabling while the old timer is blinking must not freeze an invisible drop.
            item.unk152 = 3;
            item.unk14E = 3;
            EnItem00_Update(&item.actor, &play);
            REQUIRE(killed == 0 && !(item.unk14E & item.unk150));
            enabled = 0;
            for (int frame = 0; frame < 3; ++frame) {
                EnItem00_Update(&item.actor, &play);
            }
            REQUIRE(killed == 1);
        }
    }
    enabled = 1;
    EnItem00 item = drop(ITEM00_RECOVERY_HEART, 220);
    item.actor.xzDistToPlayer = 0;
    EnItem00_Update(&item.actor, &play);
    REQUIRE(given == 1 && lastItem == ITEM_RECOVERY_HEART && item.actionFunc == func_800A6A40);
    for (int frame = 0; frame < 15; ++frame) {
        EnItem00_Update(&item.actor, &play);
    }
    REQUIRE(given == 1 && killed == 1); // collection popup must still finish
    item = drop(ITEM00_RECOVERY_HEART, -1);
    EnItem00_Update(&item.actor, &play);
    REQUIRE(killed == 0 && item.unk152 == -1); // permanent placed-heart sentinel
    item = drop(ITEM00_RECOVERY_HEART, 220);
    item.actor.gravity = -1.0f;
    item.actor.floorHeight = BGCHECK_Y_MIN - 1.0f;
    EnItem00_Update(&item.actor, &play);
    REQUIRE(killed == 1); // out-of-world cleanup still applies
    for (int yellow = 0; yellow <= 1; ++yellow) {
        item = drop(ITEM00_RUPEE_BLUE, 220);
        item.isYellowRupee = yellow;
        item.actor.xzDistToPlayer = 0;
        EnItem00_Update(&item.actor, &play);
        REQUIRE(given == 1 && lastItem == (yellow ? ITEM_RUPEE_10 : ITEM_RUPEE_BLUE));
        EnItem00_Update(&item.actor, &play);
        REQUIRE(given == 1);
    }
    puts("PASS: 2D/3D drop timeout, live toggles, blink recovery, collection cleanup and placed hearts");
}

static void TestTwinmoldDrops(void) {
    for (int kind = 0; kind < 2; ++kind) {
        EnTanron5 item = { 0 };
        item.actor.params = TWINMOLD_PROP_TYPE_ITEM_DROP_1;
        item.actor.update = DummyActorUpdate;
        item.actor.world.pos.x = 1000.0f;
        item.itemDropType = kind;
        item.timer = 2;
        enabled = 1;
        killed = given = 0;
        for (int frame = 0; frame < 1000; ++frame) {
            EnTanron5_RuinFragmentItemDrop_Update(&item.actor, &play);
        }
        REQUIRE(killed == 0 && item.timer > 50); // both 2D and 3D draws stop blinking
        customAudioAvailable = true;
        ammoCues = nativePickupCues = 0;
        item.actor.world.pos.x = 0;
        EnTanron5_RuinFragmentItemDrop_Update(&item.actor, &play);
        REQUIRE(killed == 1 && given == 1);
        REQUIRE(lastItem == (kind ? ITEM_MAGIC_JAR_BIG : ITEM_ARROWS_10));
        REQUIRE(ammoCues == (kind ? 0 : 1) && nativePickupCues == 0);
        customAudioAvailable = false;
        item.actor.update = DummyActorUpdate;
        item.timer = 2;
        EnTanron5_RuinFragmentItemDrop_Update(&item.actor, &play);
        REQUIRE(killed == 2 && given == 2 && nativePickupCues == 1);
        item.actor.world.pos.x = 1000.0f;
        item.timer = 2;
        enabled = 0;
        killed = 0;
        EnTanron5_RuinFragmentItemDrop_Update(&item.actor, &play);
        EnTanron5_RuinFragmentItemDrop_Update(&item.actor, &play);
        REQUIRE(killed == 1);
    }
    EnTanron5 fragment = { 0 };
    fragment.actor.params = TWINMOLD_PROP_TYPE_FRAGMENT_LARGE_1;
    fragment.actor.world.pos.x = 1000.0f;
    fragment.timer = 1;
    enabled = 1;
    killed = 0;
    EnTanron5_RuinFragmentItemDrop_Update(&fragment.actor, &play);
    REQUIRE(killed == 1); // preserve debris timeout
    fragment.sinkTimer = 39;
    EnTanron5_RuinFragmentItemDrop_Update(&fragment.actor, &play);
    REQUIRE(killed == 2); // preserve sinking debris cleanup
    puts("PASS: Twinmold arrow/magic drops persist and collect; debris still expires");
}

static void TestAmmoPickupSound(void) {
    for (int hasArchive = 0; hasArchive <= 1; ++hasArchive) {
        customAudioAvailable = hasArchive;
        ammoCues = nativePickupCues = 0;
        EnItem00 item = drop(ITEM00_BOMBS_A, 220);
        item.actor.xzDistToPlayer = 0;
        EnItem00_Update(&item.actor, &play);
        EnItem00_Update(&item.actor, &play);
        REQUIRE(given == 1 && lastItem == ITEM_BOMBS_5);
        REQUIRE(ammoCues == hasArchive && nativePickupCues == !hasArchive);
    }
    puts("PASS: bomb drops play one custom cue or the stock fallback");
}

static void TestFieldRefills(void) {
    seedCapacity = 30;
    INV_CONTENT(ITEM_MAGIC_BEANS) = ITEM_NONE;
    REQUIRE(Item_SelectRefillDrop(RANDOM_DROP_GRASS, 0.0f) == ITEM00_NO_DROP);
    REQUIRE(Item_SelectRefillDrop(RANDOM_DROP_POT, 1.0f / 64.0f) == ITEM00_NO_DROP);

    nei.slingshotOwned = 1;
    nei.slingshotSeeds = 27;
    INV_CONTENT(ITEM_MAGIC_BEANS) = ITEM_MAGIC_BEANS;
    AMMO(ITEM_MAGIC_BEANS) = 0;
    for (int fraction = 0; fraction < 64; ++fraction) {
        f32 roll = fraction / 64.0f;
        s16 potDrop = Item_SelectRefillDrop(RANDOM_DROP_POT, roll);
        s16 grassDrop = Item_SelectRefillDrop(RANDOM_DROP_GRASS, roll);
        REQUIRE(potDrop == (fraction >= 1 && fraction < 9 ? ITEM00_DEKU_SEEDS : ITEM00_NO_DROP));
        REQUIRE(grassDrop == (fraction == 0 ? ITEM00_MAGIC_BEAN : potDrop));
    }

    EnItem00 item = drop(ITEM00_DEKU_SEEDS, 220);
    item.actor.xzDistToPlayer = 0;
    EnItem00_Update(&item.actor, &play);
    EnItem00_Update(&item.actor, &play);
    REQUIRE(given == 0 && nei.slingshotSeeds == 30 && item.actionFunc == func_800A6A40);
    REQUIRE(Item_SelectRefillDrop(RANDOM_DROP_POT, 1.0f / 64.0f) == ITEM00_NO_DROP);

    item = drop(ITEM00_MAGIC_BEAN, 220);
    item.actor.xzDistToPlayer = 0;
    EnItem00_Update(&item.actor, &play);
    EnItem00_Update(&item.actor, &play);
    REQUIRE(given == 1 && lastItem == ITEM_MAGIC_BEANS && AMMO(ITEM_MAGIC_BEANS) == 1);
    AMMO(ITEM_MAGIC_BEANS) = 20;
    item = drop(ITEM00_MAGIC_BEAN, 220);
    item.actor.xzDistToPlayer = 0;
    EnItem00_Update(&item.actor, &play);
    REQUIRE(given == 0 && AMMO(ITEM_MAGIC_BEANS) == 20);
    REQUIRE(Item_SelectRefillDrop(RANDOM_DROP_GRASS, 0.0f) == ITEM00_NO_DROP);
    puts("PASS: field refill rolls, owned empty bean slot, seed cap and one-time native pickup");
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
    TestRegularDrops();
    TestTwinmoldDrops();
    TestAmmoPickupSound();
    TestFieldRefills();
    return 0;
}
