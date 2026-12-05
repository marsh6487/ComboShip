// Drive the real bow functions with actor allocation, input and audio fixtures.
#include "global.h"
#include "2s2h/GameInteractor/GameInteractor.h"
#include "mods/extended_equipment.h"
#include "mods/extended_inventory.h"
#include "mods/items/helpers/equip_helper.h"
#include "mods/nei_save.h"
#include "overlays/actors/ovl_En_Arrow/z_en_arrow.h"
#include "test_require.h"

SaveContext gSaveContext;
u8 gItemSlots[77] = { [ITEM_BOW] = SLOT_BOW };

#define SAVED_MAGIC gSaveContext.save.saveInfo.playerData.magic
#define SAVED_AMMO AMMO(ITEM_BOW)

static PlayState sPlay;
static Player sPlayer;
static Actor sArrow;
static NeiSaveData sNei;
static u8 sElement;
static u8 sCape;
static bool sSpawnFails;
static s32 sReleaseCount;

NeiSaveData* Nei_Save(void) {
    return &sNei;
}

u8 Sw97_EffectiveElement(u8 isSling) {
    return sElement;
}

u8 ExtEquip_CapeOwned(void) {
    return sCape;
}

static void UpdateArrow(Actor* actor, PlayState* play) {
}

Actor* Actor_SpawnAsChild(ActorContext* ctx, Actor* parent, PlayState* play, s16 actorId, f32 x, f32 y, f32 z, s16 rx,
                          s16 ry, s16 rz, s32 params) {
    REQUIRE(actorId == ACTOR_EN_ARROW);
    if (sSpawnFails) {
        return NULL;
    }
    sArrow.id = actorId;
    sArrow.params = params;
    sArrow.parent = parent;
    sArrow.update = UpdateArrow;
    parent->child = &sArrow;
    return &sArrow;
}

void Actor_Kill(Actor* actor) {
    actor->update = NULL;
}

bool Player_IsHoldingHookshot(Player* player) {
    return false;
}

PlayerExplosive Player_GetExplosiveHeld(Player* player) {
    return PLAYER_EXPLOSIVE_NONE;
}

void Player_InitItemAction(PlayState* play, Player* player, PlayerItemAction itemAction) {
    player->heldItemAction = itemAction;
}

s32 Player_UpperAction_7(Player* player, PlayState* play) {
    return 0;
}

void Player_SetUpperAction(PlayState* play, Player* player, PlayerUpperActionFunc action) {
    player->upperActionFunc = action;
}

void Player_PlaySfx(Player* player, u16 sfxId) {
}

void Audio_PlaySfx(u16 sfxId) {
}

void Player_RequestRumble(PlayState* play, Player* player, s32 intensity, s32 timer, s32 step, s32 distSq) {
}

u8 Nei_ArmsHookVariant(Player* player) {
    return 0;
}

u8 SwitchHook_GetCharges(void) {
    return 0;
}

void Inventory_ChangeAmmo(s16 item, s16 amount) {
    REQUIRE(item == ITEM_BOW);
    SAVED_AMMO += amount;
}

s32 Magic_Consume(PlayState* play, s16 amount, s16 type) {
    REQUIRE(type == MAGIC_CONSUME_NOW);
    REQUIRE(SAVED_MAGIC >= amount);
    SAVED_MAGIC -= amount;
    return true;
}

void GameInteractor_ExecuteOnPlayerReleaseHeldActor(PlayState* play, Player* player, Actor* heldActor) {
    REQUIRE(heldActor == &sArrow && heldActor->update != NULL);
    sReleaseCount++;
}

#include "medallion_arrow_magic_production.inc"

static void Reset(void) {
    memset(&gSaveContext, 0, sizeof(gSaveContext));
    memset(&sPlayer, 0, sizeof(sPlayer));
    memset(&sPlay, 0, sizeof(sPlay));
    memset(&sArrow, 0, sizeof(sArrow));
    memset(&sNei, 0, sizeof(sNei));
    gSaveContext.magicCapacity = 48;
    gSaveContext.save.saveInfo.playerData.isMagicAcquired = true;
    sPlayer.heldItemAction = PLAYER_IA_BOW;
    sPlayer.transformation = PLAYER_FORM_HUMAN;
    sPlayer.unk_B28 = 1;
    sElement = SW97_ELEM_NONE;
    sCape = 0;
    sSpawnFails = false;
    sReleaseCount = 0;
    SAVED_MAGIC = 24;
    SAVED_AMMO = 10;
}

static void Nock(u8 element, ArrowType expected) {
    sElement = element;
    REQUIRE(func_808306F8(&sPlayer, &sPlay));
    REQUIRE(sPlayer.heldActor == &sArrow && sArrow.params == expected);
}

static void TestAllMedallions(void) {
    const s16 costs[] = { 2, 2, 4, 2, 2, 2 };
    for (u8 element = SW97_ELEM_FIRE; element <= SW97_ELEM_WIND; element++) {
        s16 cost = costs[element - SW97_ELEM_FIRE];
        ArrowType infused = ARROW_TYPE_SW97_FIRE + (element - SW97_ELEM_FIRE);
        Reset();
        Nock(element, infused);
        REQUIRE(SAVED_MAGIC == 24 && SAVED_AMMO == 10);
        // Selection can change while nocked. Spend the price of the shot actually in the bow.
        sElement = SW97_ELEM_NONE;
        REQUIRE(func_80831194(&sPlay, &sPlayer));
        REQUIRE(SAVED_MAGIC == 24 - cost && SAVED_AMMO == 9 && sReleaseCount == 1);
        REQUIRE(!func_80831194(&sPlay, &sPlayer));
        REQUIRE(SAVED_MAGIC == 24 - cost && SAVED_AMMO == 9 && sReleaseCount == 1);

        Reset();
        SAVED_MAGIC = cost - 1;
        Nock(element, ARROW_TYPE_NORMAL);
        REQUIRE(func_80831194(&sPlay, &sPlayer));
        REQUIRE(SAVED_MAGIC == cost - 1 && SAVED_AMMO == 9 && sReleaseCount == 1);

        Reset();
        Nock(element, infused);
        SAVED_MAGIC = cost - 1;
        REQUIRE(!func_80831194(&sPlay, &sPlayer));
        REQUIRE(SAVED_MAGIC == cost - 1 && SAVED_AMMO == 10 && sReleaseCount == 0);
        REQUIRE(sArrow.update == NULL && sPlayer.heldActor == NULL);
    }
}

static void TestCancellation(void) {
    Reset();
    Nock(SW97_ELEM_WIND, ARROW_TYPE_SW97_WIND);
    sPlayer.unk_D57 = 4;
    Player_DetachHeldActor(&sPlay, &sPlayer);
    REQUIRE(sArrow.update == NULL && sPlayer.heldActor == NULL);
    REQUIRE(SAVED_MAGIC == 24 && SAVED_AMMO == 10 && sReleaseCount == 0);

    Reset();
    Nock(SW97_ELEM_SOUL, ARROW_TYPE_SW97_SOUL);
    Actor_Kill(&sArrow);
    REQUIRE(!func_80831194(&sPlay, &sPlayer));
    REQUIRE(SAVED_MAGIC == 24 && SAVED_AMMO == 10 && sReleaseCount == 0);

    Reset();
    sSpawnFails = true;
    sElement = SW97_ELEM_DARK;
    REQUIRE(func_808306F8(&sPlayer, &sPlay));
    REQUIRE(!func_80831194(&sPlay, &sPlayer));
    REQUIRE(SAVED_MAGIC == 24 && SAVED_AMMO == 10 && sReleaseCount == 0);
}

static void TestMagicPolicies(void) {
    Reset();
    sCape = 1;
    SAVED_MAGIC = 2;
    Nock(SW97_ELEM_LIGHT, ARROW_TYPE_SW97_LIGHT);
    REQUIRE(func_80831194(&sPlay, &sPlayer) && SAVED_MAGIC == 0);

    Reset();
    SAVED_MAGIC = 0;
    WEEKEVENTREG(WEEKEVENTREG_DRANK_CHATEAU_ROMANI >> 8) |= WEEKEVENTREG_DRANK_CHATEAU_ROMANI & 0xFF;
    Nock(SW97_ELEM_SOUL, ARROW_TYPE_SW97_SOUL);
    REQUIRE(func_80831194(&sPlay, &sPlayer) && SAVED_MAGIC == 0);

    Reset();
    SAVED_MAGIC = 0;
    gSaveContext.save.shipSaveInfo.saveType = SAVETYPE_RANDO;
    gSaveContext.save.shipSaveInfo.rando.randoInf[RANDO_INF_INFINITE_MAGIC / 16] |= 1u
                                                                                    << (RANDO_INF_INFINITE_MAGIC % 16);
    Nock(SW97_ELEM_DARK, ARROW_TYPE_SW97_DARK);
    REQUIRE(func_80831194(&sPlay, &sPlayer) && SAVED_MAGIC == 0);

    Reset();
    gSaveContext.magicCapacity = 0;
    Nock(SW97_ELEM_ICE, ARROW_TYPE_NORMAL);
}

static void TestOtherProjectiles(void) {
    Reset();
    sPlayer.heldItemAction = PLAYER_IA_BOW_LIGHT;
    Nock(SW97_ELEM_NONE, ARROW_TYPE_LIGHT);
    REQUIRE(SAVED_MAGIC == 16);
    REQUIRE(func_80831194(&sPlay, &sPlayer) && SAVED_MAGIC == 16);

    Reset();
    sPlayer.heldItemAction = PLAYER_IA_SLINGSHOT;
    sNei.slingshotSeeds = 5;
    Nock(SW97_ELEM_FIRE, ARROW_TYPE_SEED_FIRE);
    REQUIRE(func_80831194(&sPlay, &sPlayer));
    REQUIRE(SAVED_MAGIC == 24 && sNei.slingshotSeeds == 4);

    Reset();
    sPlayer.stateFlags1 |= PLAYER_STATE1_800000;
    Nock(SW97_ELEM_WIND, ARROW_TYPE_NORMAL_HORSE);
    REQUIRE(func_80831194(&sPlay, &sPlayer) && SAVED_MAGIC == 24);

    Reset();
    sPlayer.transformation = PLAYER_FORM_DEKU;
    sPlayer.heldItemAction = PLAYER_IA_DEKU_NUT;
    Nock(SW97_ELEM_LIGHT, ARROW_TYPE_DEKU_BUBBLE);
    REQUIRE(SAVED_MAGIC == 22);
    REQUIRE(func_80831194(&sPlay, &sPlayer) && SAVED_MAGIC == 22 && SAVED_AMMO == 10);
}

int main(void) {
    TestAllMedallions();
    TestCancellation();
    TestMagicPolicies();
    TestOtherProjectiles();
    puts("PASS 2Ship medallion arrow affordability, release charges, cancellation and native projectile parity");
    return 0;
}
