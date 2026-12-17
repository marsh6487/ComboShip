// Engine services are boundaries; init/charge/destroy, selection and damage
// dispatch below are production code compiled against the actual native ABI.
#include "din_fire_sword.h"
#include "global.h"
#include "mods/boss_remains/boss_remains.h"
#include "mods/extended_equipment.h"
#include "mods/extended_player.h"
#include "mods/items/helpers/equip_helper.h"
#include "mods/nei_save.h"
#include "overlays/actors/ovl_En_M_Thunder/z_en_m_thunder.h"
#include "spin_attack_style.h"
#include "sword_element.h"
#include "../../combo/gameplay/OptionalSwordBeam.h"
#include "../../combo/render/SpinAttackRodStyle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL native spin line %d: %s\n", __LINE__, #c);         \
      abort();                                                                 \
    }                                                                          \
  } while (0)
SaveContext gSaveContext;
f32 gSfxDefaultFreqAndVolScale = 1;
s8 gSfxDefaultReverb;
static PlayState play;
static Player player;
static NeiSaveData nei;
static int style = 6, effects = 1, element, denied, killed, consumes, resets,
           transformed, cone, fierceDeity, extendedEquipment;
static s32 beamStyle, legacyBeamStyle, otherBeamStyle, spawnDenied, spawnAttempts, wall, cape, infinite;
static EnMThunder spawnedBeam;
static LightNode node;

#ifdef HOST_MM
#include "mods/forms/custom_forms.h"
#include "overlays/actors/ovl_Eff_Dust/z_eff_dust.h"
#define INFO(c) (&(c)->elem)
#define FLAGS(c) ((c)->elem.atDmgInfo.dmgFlags)
#define CHARGE EnMThunder_Charge
#define CHARGE_AMOUNT player.unk_B08
#define SPIN_FLAG PLAYER_STATE2_20000
#define LIST(cat) play.actorCtx.actorLists[cat].first
#define MAGIC_ACQUIRED gSaveContext.save.saveInfo.playerData.isMagicAcquired
#define MAGIC_AMOUNT gSaveContext.save.saveInfo.playerData.magic
#define SCENE play.sceneId
#define FIRE DMG_FIRE_ARROW
#define ICE DMG_ICE_ARROW
#define LIGHT DMG_LIGHT_ARROW
u8 gNeiMasterBeamFree;
s32 CustomForms_ActiveForm(void) { return transformed ? 0 : -1; }
s32 AdultLink_IsActive(void) { return 0; }
void EnMThunder_Spin_Attack(EnMThunder *s, PlayState *p) {
  (void)s;
  (void)p;
}
void EnMThunder_Spin_AttackNoMagic(EnMThunder *s, PlayState *p) {
  (void)s;
  (void)p;
}
void EnMThunder_SwordBeam_Attack(EnMThunder *s, PlayState *p) {
  (void)s;
  (void)p;
}
void EnMThunder_UnkType_Setup(EnMThunder *s, PlayState *p) {
  (void)s;
  (void)p;
}
void EnMThunder_AdjustLights(PlayState *p, f32 f) {
  (void)p;
  (void)f;
}
s32 Magic_Consume(PlayState *p, s16 amount, s16 mode) {
  (void)p;
  ++consumes;
  if (denied || MAGIC_AMOUNT < amount)
    return false;
  if (mode == MAGIC_CONSUME_NOW)
    MAGIC_AMOUNT -= amount;
  return true;
}
void AudioSfx_PlaySfx(u16 a, Vec3f *b, u8 c, f32 *d, f32 *e, s8 *f) {}
void Audio_PlaySfx_SwordCharge(Vec3f *a, u8 b) {}
bool Play_InCsMode(PlayState *p) { return false; }
bool Player_CheckHostileLockOn(Player *p) { return p->focusActor != NULL; }
#else
#include "mods/transformation_masks/transformation_masks.h"
#define INFO(c) (&(c)->info)
#define FLAGS(c) ((c)->info.toucher.dmgFlags)
#define CHARGE EnMThunder_ChargingSpinAttack
#define CHARGE_AMOUNT player.unk_858
#define SPIN_FLAG PLAYER_STATE2_SPIN_ATTACKING
#define LIST(cat) play.actorCtx.actorLists[cat].head
#define MAGIC_ACQUIRED gSaveContext.isMagicAcquired
#define MAGIC_AMOUNT gSaveContext.magic
#define SCENE play.sceneNum
#define FIRE DMG_ARROW_FIRE
#define ICE DMG_ARROW_ICE
#define LIGHT DMG_ARROW_LIGHT
u8 TransformMasks_IsTransformedAny(void) { return transformed || fierceDeity; }
s32 Player_IsFDHoldingSword(Player* p) {
  return fierceDeity && p->heldItemAction == PLAYER_IA_SWORD_KOKIRI;
}
u8 GerudoMhr_UsesConeBurst(Player *p) { return cone; }
void EnMThunder_SpinAttacking(EnMThunder *s, PlayState *p) {
  (void)s;
  (void)p;
}
void EnMThunder_EmptySpinAttack(EnMThunder *s, PlayState *p) {
  (void)s;
  (void)p;
}
static void EnMThunder_SwordBeamAction(EnMThunder *s, PlayState *p) {
  (void)s;
  (void)p;
}
void EnMThunder_AdjustEnvLights(PlayState *p, f32 f) {
  (void)p;
  (void)f;
}
s32 Magic_RequestChange(PlayState *p, s16 amount, s16 mode) {
  (void)p;
  ++consumes;
  if (denied || MAGIC_AMOUNT < amount)
    return false;
  if (mode == MAGIC_CONSUME_NOW)
    MAGIC_AMOUNT -= amount;
  return true;
}
void Audio_PlaySfxGeneral(u16 a, Vec3f *b, u8 c, f32 *d, f32 *e, s8 *f) {}
void func_800F4254(Vec3f *a, u8 b) {}
s32 Play_InCsMode(PlayState *p) { return false; }
s32 Player_CheckHostileLockOn(Player *p) { return p->focusActor != NULL; }
s32 Flags_GetRandomizerInf(RandomizerInf flag) {
  return infinite && flag == RAND_INF_HAS_INFINITE_MAGIC_METER;
}
#endif

static void live(Actor *a, PlayState *p) {
  (void)a;
  (void)p;
}
NeiSaveData *Nei_Save(void) { return &nei; }
u8 WeaponUpgrade_KokiriLevel(void) { return 0; }
u8 WeaponUpgrade_HasTrueMaster(void) { return 0; }
u8 WeaponUpgrade_HasGreatFairy(void) { return 0; }
u8 ExtEquip_IsEnabled(void) { return extendedEquipment; }
u8 ExtEquip_CapeOwned(void) { return cape; }
u8 ExtEquip_ShouldHideSwordDL(void) { return 0; }
u8 FourSword_IsEquipped(void) { return 0; }
s32 BossRemains_IsOdolwaWorn(void) { return 0; }
s32 BossRemains_IsGohtWorn(void) { return 0; }
int32_t CVarGetInteger(const char *key, int32_t fallback) {
#ifdef HOST_MM
  const char *beamKey = SWORD_BEAM_MM_CVAR, *otherBeamKey = SWORD_BEAM_OOT_CVAR;
#else
  const char *beamKey = SWORD_BEAM_OOT_CVAR, *otherBeamKey = SWORD_BEAM_MM_CVAR;
#endif
  if (!strcmp(key, beamKey))
    return beamStyle >= 0 ? beamStyle : fallback;
  if (!strcmp(key, otherBeamKey))
    return otherBeamStyle;
  if (!strcmp(key, SWORD_BEAM_LEGACY_CVAR))
    return legacyBeamStyle;
  if (!strcmp(key, CW_SPIN_STYLE_CVAR))
    return style;
  if (!strcmp(key, CW_SPIN_ELEMENT_EFFECTS_CVAR))
    return effects;
  if (!strcmp(key, "gEnhancements.DinFireSwordDamage"))
    return element == 1;
  if (!strcmp(key, "gEnhancements.IceSwordDamage"))
    return element == 2;
  if (!strcmp(key, "gEnhancements.LightSwordDamage"))
    return element == 3;
  return fallback;
}
s32 Collider_InitCylinder(PlayState *p, ColliderCylinder *c) {
  memset(c, 0, sizeof(*c));
  return 1;
}
s32 Collider_SetCylinder(PlayState *p, ColliderCylinder *c, Actor *a,
                         ColliderCylinderInit *init) {
  c->base.actor = a;
#ifdef HOST_MM
  c->elem.atDmgInfo.dmgFlags = init->elem.atDmgInfo.dmgFlags;
#else
  c->info.toucher.dmgFlags = init->info.toucher.dmgFlags;
#endif
  return 1;
}
s32 Collider_DestroyCylinder(PlayState *p, ColliderCylinder *c) { return 1; }
#ifdef HOST_MM
void Lights_PointNoGlowSetInfo(LightInfo *i, s16 x, s16 y, s16 z, u8 r, u8 g,
                              u8 b, s16 rad) {}
#else
void Lights_PointNoGlowSetInfo(LightInfo *i, f32 x, f32 y, f32 z, u8 r, u8 g,
                              u8 b, s16 rad) {}
#endif
LightNode *LightContext_InsertLight(PlayState *p, LightContext *l,
                                    LightInfo *i) {
  return &node;
}
void LightContext_RemoveLight(PlayState *p, LightContext *l, LightNode *n) {}
void Actor_SetScale(Actor *a, f32 s) {
  a->scale.x = a->scale.y = a->scale.z = s;
}
void Actor_Kill(Actor *a) {
  ++killed;
  a->update = NULL;
  a->draw = NULL;
}
void Magic_Reset(PlayState *p) { ++resets; }
void Rumble_Request(f32 dist, u8 intensity, u8 timer, u8 step) {}
Actor *Actor_SpawnAsChild(ActorContext *c, Actor *a, PlayState *p, s16 id,
                          f32 x, f32 y, f32 z, s16 rx, s16 ry, s16 rz,
#ifdef HOST_MM
                          s32 params
#else
                           s16 params
#endif
) {
  return NULL;
}

void CHARGE(EnMThunder *s, PlayState *p);
void EnMThunder_Init(Actor *actor, PlayState *play);

Actor *Actor_Spawn(ActorContext *c, PlayState *p, s16 id, f32 x, f32 y, f32 z, s16 rx, s16 ry, s16 rz,
#ifdef HOST_MM
                  s32 params
#else
                  s16 params
#endif
) {
  CHECK(c == &p->actorCtx && id == ACTOR_EN_M_THUNDER);
  spawnAttempts++;
  if (spawnDenied)
    return NULL;
  memset(&spawnedBeam, 0, sizeof(spawnedBeam));
  spawnedBeam.actor.world.pos = (Vec3f){x, y, z};
  spawnedBeam.actor.world.rot = (Vec3s){rx, ry, rz};
  spawnedBeam.actor.params = params;
  spawnedBeam.actor.update = live;
  spawnedBeam.actor.room = 2;
  EnMThunder_Init(&spawnedBeam.actor, p);
  return &spawnedBeam.actor;
}

f32 Math_Vec3f_DistXYZ(Vec3f *from, Vec3f *to) { return to->z - from->z; }
f32 Player_GetHeight(Player *p) { return 44.0f; }
s16 Math_Vec3f_Yaw(Vec3f *from, Vec3f *to) { return 0x1800; }
s16 Math_Vec3f_Pitch(Vec3f *from, Vec3f *to) { return 0x800; }
f32 Math_SinS(s16 angle) { return 0.0f; }
f32 Math_CosS(s16 angle) { return angle == (s16)0x8000 ? -1.0f : 1.0f; }
s32 BgCheck_EntityLineTest1(CollisionContext *ctx, Vec3f *from, Vec3f *to, Vec3f *hit, CollisionPoly **poly,
                           s32 walls, s32 floors, s32 ceilings, s32 oneFace, s32 *bgId) {
  CHECK(ctx == &play.colCtx && walls && floors && ceilings && !oneFace);
  return wall != 0 && from->z < wall && to->z >= wall;
}
#include "spin_actor_production.inc"

static void setup(EnMThunder *s) {
  memset(&play, 0, sizeof(play));
  memset(&player, 0, sizeof(player));
  memset(&gSaveContext, 0, sizeof(gSaveContext));
  memset(&nei, 0, sizeof(nei));
  memset(s, 0, sizeof(*s));
  LIST(ACTORCAT_PLAYER) = &player.actor;
  LIST(ACTORCAT_ITEMACTION) = &s->actor;
  player.actor.scale.y = 1;
  player.heldItemId = ITEM_SWORD_KOKIRI;
  player.heldItemAction = PLAYER_IA_SWORD_KOKIRI;
  player.stateFlags1 = PLAYER_STATE1_CHARGING_SPIN_ATTACK;
#ifdef HOST_MM
  player.transformation = PLAYER_FORM_HUMAN;
  player.meleeWeaponAnimation = PLAYER_MWA_SPIN_ATTACK_1H;
  s->actor.params = 0x100;
#else
  player.meleeWeaponAnimation = 0x18;
  s->actor.params = 0x101;
#endif
  s->actor.id = ACTOR_EN_M_THUNDER;
  s->actor.category = ACTORCAT_ITEMACTION;
  s->actor.update = live;
  MAGIC_ACQUIRED = 1;
  MAGIC_AMOUNT = 30;
  style = 6;
  effects = 1;
  element = 0;
  denied = killed = consumes = resets = transformed = cone = 0;
  fierceDeity = extendedEquipment = 0;
  beamStyle = -1;
  legacyBeamStyle = otherBeamStyle = SWORD_BEAM_OFF;
  spawnDenied = spawnAttempts = wall = cape = infinite = 0;
}

static void test_optional_beam(EnMThunder *native) {
  setup(native);
  Actor target = {0};
  target.category = ACTORCAT_ENEMY;
  target.update = live;
  target.focus.pos.z = 100.0f;
  player.focusActor = &target;
  CHECK(!EnMThunder_TrySpawnOptionalBeam(&play, &player) && spawnAttempts == 0);

  otherBeamStyle = SWORD_BEAM_FIERCE_DEITY;
  CHECK(!EnMThunder_TrySpawnOptionalBeam(&play, &player) && spawnAttempts == 0);
  legacyBeamStyle = SWORD_BEAM_SHADOW;
  beamStyle = SWORD_BEAM_OFF;
  CHECK(!EnMThunder_TrySpawnOptionalBeam(&play, &player) && spawnAttempts == 0);
  beamStyle = -1;
  player.focusActor = NULL;
  // An unset limb cache must still launch an unaimed beam near the player.
  player.actor.world.pos = (Vec3f){10.0f, 5.0f, 0.0f};
  player.heldItemAction = PLAYER_IA_HAMMER;
  CHECK(!EnMThunder_TrySpawnOptionalBeam(&play, &player) && spawnAttempts == 0);
  player.heldItemAction = PLAYER_IA_SWORD_KOKIRI;
  MAGIC_ACQUIRED = 0;
  MAGIC_AMOUNT = 0;
  gSaveContext.magicState = MAGIC_STATE_CONSUME_SETUP;
  spawnDenied = 1;
  CHECK(!EnMThunder_TrySpawnOptionalBeam(&play, &player) && spawnAttempts == 1);
  spawnDenied = 0;
  CHECK(EnMThunder_TrySpawnOptionalBeam(&play, &player) && spawnAttempts == 2 && MAGIC_AMOUNT == 0);
  CHECK(gSaveContext.magicState == MAGIC_STATE_CONSUME_SETUP && consumes == 0);
  CHECK(!spawnedBeam.spinStyle.eligible && spawnedBeam.actor.room == 2);
  CHECK(spawnedBeam.collider.dim.height == OPTIONAL_BEAM_HEIGHT);
  CHECK(spawnedBeam.actor.world.pos.x == player.actor.world.pos.x);
  CHECK(spawnedBeam.actor.world.pos.y == 5.0f + Player_GetHeight(&player) * 0.55f);
  CHECK(spawnedBeam.actor.world.rot.x == 0 && spawnedBeam.actor.world.rot.y == player.actor.shape.rot.y);
#ifdef HOST_MM
  CHECK(spawnedBeam.type == ENMTHUNDER_TYPE_SHADOW_BEAM);
  CHECK(FLAGS(&spawnedBeam.collider) == DMG_SWORD);
#else
  CHECK(spawnedBeam.actor.params == EN_M_THUNDER_SHADOW_BEAM);
  CHECK(FLAGS(&spawnedBeam.collider) == DMG_SLASH_MASTER);
#endif
  CHECK(OptionalBeam_Move(&play, &spawnedBeam.actor));
  CHECK(spawnedBeam.actor.world.pos.z == OPTIONAL_BEAM_SPEED);
  wall = 70;
  CHECK(!OptionalBeam_Move(&play, &spawnedBeam.actor) && spawnedBeam.actor.update == NULL && killed == 1);
  CHECK(spawnedBeam.actor.world.pos.z == OPTIONAL_BEAM_SPEED);
  beamStyle = SWORD_BEAM_FIERCE_DEITY;
  player.actor.shape.rot.y = 0x2600;
  player.focusActor = &target;
  target.focus.pos.z = 400.0f;
  CHECK(EnMThunder_TrySpawnOptionalBeam(&play, &player) && spawnAttempts == 3);
  CHECK(spawnedBeam.actor.world.rot.x == 0 && spawnedBeam.actor.world.rot.y == 0x2600);
  target.focus.pos.z = 100.0f;
  CHECK(EnMThunder_TrySpawnOptionalBeam(&play, &player) && spawnAttempts == 4);
  CHECK(spawnedBeam.actor.world.rot.x == 0x800 && spawnedBeam.actor.world.rot.y == 0x1800);
  CHECK(MAGIC_AMOUNT == 0 && consumes == 0);
#ifdef HOST_MM
  CHECK(spawnedBeam.type == ENMTHUNDER_TYPE_FIERCE_BEAM);
#else
  CHECK(spawnedBeam.actor.params == EN_M_THUNDER_FIERCE_BEAM);
#endif
  Color_RGBA8 blue = OptionalBeam_PrimColor(false);
  Color_RGBA8 red = OptionalBeam_PrimColor(true);
  Color_RGBA8 shadow = OptionalBeam_EnvColor(true);
  CHECK(blue.b > blue.r && red.r > red.b && shadow.r < 20 && shadow.g < 20 && shadow.b < 20);
  puts("PASS per-game sword beams, forward and aimed free casts, legacy preference and wall collision");
}

int main(void) {
  EnMThunder s;
  setup(&s);
  element = 1;
  EnMThunder_Init(&s.actor, &play);
  CHECK(s.spinStyle.style == CW_SPIN_STYLE_ASTRAL && s.spinStyle.element == 1 &&
        !s.spinStyle.released);
  style = 7;
  effects = 0;
  CHARGE_AMOUNT = .5f;
  CHARGE(&s, &play);
  CHECK(s.spinStyle.style == CW_SPIN_STYLE_ASTRAL &&
        s.spinStyle.effectsEnabled == 1);
  CHECK(consumes == 1 && MAGIC_AMOUNT == 30);
  element = 2;
  play.pauseCtx.state = 1;
  CHARGE(&s, &play);
  CHECK(s.spinStyle.element == 1);
  play.pauseCtx.state = 0;
  CHARGE(&s, &play);
  CHECK(s.spinStyle.element == 2);
  player.stateFlags2 |= SPIN_FLAG;
  CHARGE(&s, &play);
  CHECK(s.spinStyle.released && s.spinStyle.element == 2);
  CHECK(FLAGS(&s.collider) == (s.spinStyle.originalFlags | ICE));
  CHECK(SpinAttack_OriginalDamageFlags(&play, INFO(&s.collider)) ==
        s.spinStyle.originalFlags);
  CHECK(DinFireSword_OriginalDamageFlags(&play, INFO(&s.collider)) ==
        s.spinStyle.originalFlags);
  s.actor.update = NULL;
  CHECK(SpinAttack_OriginalDamageFlags(&play, INFO(&s.collider)) ==
        FLAGS(&s.collider));
  s.actor.update = live;
  LIST(ACTORCAT_ITEMACTION) = NULL;
  CHECK(SpinAttack_OriginalDamageFlags(&play, INFO(&s.collider)) ==
        FLAGS(&s.collider));
  LIST(ACTORCAT_ITEMACTION) = &s.actor;
  element = 3;
  EnMThunder_PreviewStyle(&s, &play);
  CHECK(s.spinStyle.element == 2);
  CHECK(EnMThunder_VisualStyle(&s, &play).accentElement == 2);
  ColliderCylinder unrelated = s.collider;
  CHECK(SpinAttack_OriginalDamageFlags(&play, INFO(&unrelated)) ==
        FLAGS(&unrelated));
  ++SCENE;
  CHECK(SpinAttack_OriginalDamageFlags(&play, INFO(&s.collider)) ==
        FLAGS(&s.collider));
  --SCENE;
  const u32 original = s.spinStyle.originalFlags;
  EnMThunder_Destroy(&s.actor, &play);
  CHECK(!s.spinStyle.eligible && FLAGS(&s.collider) == original);

  for (int variant = 0; variant < CW_SPIN_STYLE_COUNT; ++variant) {
    setup(&s);
    style = variant;
    player.stateFlags2 = SPIN_FLAG;
    EnMThunder_Init(&s.actor, &play);
    CHECK(s.spinStyle.released && s.spinStyle.element == 0 && consumes == 1);
    CHECK(EnMThunder_VisualStyle(&s, &play).style == variant);
  }

  const int rods[] = {PLAYER_IA_ROD_FIRE, PLAYER_IA_ROD_ICE, PLAYER_IA_ROD_LIGHT};
  for (int rod = 0; rod < ARRAY_COUNT(rods); ++rod) {
    for (int attack = 0; attack < 3; ++attack) {
      setup(&s);
      player.heldItemId = ITEM_NONE;
      player.heldItemAction = rods[rod];
      element = 3;
      effects = 0;
      s.actor.params = 0x103;
      if (attack == 0)
        player.stateFlags2 |= SPIN_FLAG;
      EnMThunder_Init(&s.actor, &play);
      if (attack != 0) {
        CHECK(EnMThunder_BurstStyle(&s, &play).style == CW_SPIN_STYLE_NATIVE);
        CHARGE_AMOUNT = attack == 2 ? 1.0f : .5f;
        player.stateFlags2 |= SPIN_FLAG;
        CHARGE(&s, &play);
      }
      CwSpinVisualSelection burst = EnMThunder_BurstStyle(&s, &play);
      CHECK(s.spinStyle.released && burst.style == CW_SPIN_STYLE_FIRE + rod);
      CHECK(!burst.accentElement && !burst.nativeMaterialElement);
      CHECK(EnMThunder_VisualStyle(&s, &play).style == CW_SPIN_STYLE_NATIVE);
      CHECK(FLAGS(&s.collider) == s.spinStyle.originalFlags);
      player.heldItemAction = PLAYER_IA_SWORD_KOKIRI;
      CHECK(EnMThunder_BurstStyle(&s, &play).style == burst.style);
      ++SCENE;
      CHECK(EnMThunder_BurstStyle(&s, &play).style == CW_SPIN_STYLE_NATIVE);
    }
  }

  // Quick spins and both charge tiers retain native hit flags even when an
  // element override is enabled for regular swords.
  for (int weapon = 0; weapon < 4; ++weapon) {
    for (int attack = 0; attack < 3; ++attack) {
      const int quick = attack == 0;
      const int great = attack == 2;
      setup(&s);
      element = 1;
      style = CW_SPIN_STYLE_ARCANE;
      if (weapon < 3) {
        extendedEquipment = 1;
        player.heldItemId = ITEM_EXT_SWORD_1 + weapon;
#ifndef HOST_MM
        if (weapon == 0) {
          player.heldItemAction = PLAYER_IA_SWORD_MASTER;
          s.actor.params = 0x102;
        }
#endif
      } else {
        fierceDeity = 1;
#ifdef HOST_MM
        player.transformation = PLAYER_FORM_FIERCE_DEITY;
        player.heldItemId = ITEM_SWORD_DEITY;
        player.heldItemAction = PLAYER_IA_SWORD_TWO_HANDED;
        player.meleeWeaponAnimation = PLAYER_MWA_SPIN_ATTACK_2H;
        s.actor.params = 0x103;
#else
        s.actor.params = 0x103;
#endif
      }
      if (quick) {
        s.actor.params &= 0xFF;
        player.stateFlags2 = SPIN_FLAG;
      }
      EnMThunder_Init(&s.actor, &play);
      if (!quick) {
        CHARGE_AMOUNT = great ? 1.0f : .5f;
        CHARGE(&s, &play);
        CwSpinVisualSelection preview = EnMThunder_VisualStyle(&s, &play);
        CHECK(preview.style == CW_SPIN_STYLE_ARCANE && !preview.accentElement);
        style = CW_SPIN_STYLE_DARK_ENERGY;
        player.stateFlags2 |= SPIN_FLAG;
        CHARGE(&s, &play);
      }
      CwSpinVisualSelection visual = EnMThunder_VisualStyle(&s, &play);
      CHECK(s.spinStyle.released && visual.style == CW_SPIN_STYLE_ARCANE &&
            !visual.accentElement && !visual.nativeMaterialElement);
      CHECK(FLAGS(&s.collider) == s.spinStyle.originalFlags &&
            !(FLAGS(&s.collider) & (FIRE | ICE | LIGHT)));
#ifdef HOST_MM
      CHECK(s.subtype == (great ? 0 : 1) && s.timer == 8);
      CHECK(s.scaleTarget == (weapon == 3 ? (great ? 6 : 4) : (great ? 3 : 2)));
      CHECK(s.collider.elem.atDmgInfo.damage == (weapon == 3 ? 4 : 1));
#else
      CHECK(s.attackStrength == (great ? 0 : 1) && s.followPlayerTimer == 8);
      CHECK(s.targetScale == (weapon == 0 ? (great ? 4 : 2) : (great ? 8 : 4)));
#endif
    }
  }

  setup(&s);
  player.heldItemId = ITEM_EXT_SWORD_3;
  EnMThunder_Init(&s.actor, &play);
  CHECK(EnMThunder_VisualStyle(&s, &play).style == CW_SPIN_STYLE_NATIVE);
  setup(&s);
  extendedEquipment = 1;
  player.heldItemId = ITEM_EXT_SWORD_3;
  player.heldItemAction = PLAYER_IA_NONE;
  EnMThunder_Init(&s.actor, &play);
  CHECK(EnMThunder_VisualStyle(&s, &play).style == CW_SPIN_STYLE_NATIVE);
  setup(&s);
  fierceDeity = 1;
  player.heldItemId = ITEM_NONE;
  player.heldItemAction = PLAYER_IA_NONE;
#ifdef HOST_MM
  player.transformation = PLAYER_FORM_FIERCE_DEITY;
#endif
  EnMThunder_Init(&s.actor, &play);
  CHECK(EnMThunder_VisualStyle(&s, &play).style == CW_SPIN_STYLE_NATIVE);
#ifdef HOST_MM
  for (int upgrade = 0; upgrade <= 1; ++upgrade) {
    setup(&s);
    element = 1;
    player.stateFlags2 = SPIN_FLAG;
    if (upgrade)
      WEEKEVENTREG(WEEKEVENTREG_RECEIVED_GREAT_SPIN_ATTACK >> 8) |= WEEKEVENTREG_RECEIVED_GREAT_SPIN_ATTACK & 0xFF;
    EnMThunder_Init(&s.actor, &play);
    CHECK(s.subtype == (upgrade ? 0 : 1) && s.scaleTarget == (upgrade ? 3 : 2));
    CHECK(s.spinStyle.released &&
          FLAGS(&s.collider) == (s.spinStyle.originalFlags | FIRE));
  }
  setup(&s);
  player.transformation = PLAYER_FORM_FIERCE_DEITY;
  player.heldItemId = ITEM_SWORD_DEITY;
  player.heldItemAction = PLAYER_IA_SWORD_TWO_HANDED;
  s.actor.params = 0x103;
  element = 1;
  player.stateFlags2 = SPIN_FLAG;
  player.meleeWeaponAnimation = 0;
  EnMThunder_Init(&s.actor, &play);
  CHECK(s.subtype >= 2 && FLAGS(&s.collider) == DMG_SWORD_BEAM &&
        !s.spinStyle.released);
  CHECK(EnMThunder_VisualStyle(&s, &play).style == CW_SPIN_STYLE_NATIVE);
#else
  setup(&s);
  fierceDeity = 1;
  element = 1;
  s.actor.params |= EN_M_THUNDER_SWORD_BEAM_FLAG;
  EnMThunder_Init(&s.actor, &play);
  CHECK(s.attackStrength == 2 && FLAGS(&s.collider) == 0x02000000 &&
        !s.spinStyle.released && consumes == 0);
  CHECK(EnMThunder_VisualStyle(&s, &play).style == CW_SPIN_STYLE_NATIVE);
  setup(&s);
  element = 1;
  cone = 1;
  player.stateFlags2 = SPIN_FLAG;
  EnMThunder_Init(&s.actor, &play);
  CHECK(!s.spinStyle.eligible && s.spinStyle.element == 0);
  CHECK(EnMThunder_VisualStyle(&s, &play).style == CW_SPIN_STYLE_NATIVE);
#endif

  setup(&s);
  MAGIC_ACQUIRED = 0;
  player.stateFlags2 = SPIN_FLAG;
  EnMThunder_Init(&s.actor, &play);
  CHECK(killed == 1 && !s.spinStyle.released);
  setup(&s);
  MAGIC_AMOUNT = 0;
  player.stateFlags2 = SPIN_FLAG;
  EnMThunder_Init(&s.actor, &play);
  CHECK(killed == 1 && !s.spinStyle.released);
  setup(&s);
  denied = 1;
  player.stateFlags2 = SPIN_FLAG;
  EnMThunder_Init(&s.actor, &play);
  CHECK(killed == 1 && !s.spinStyle.released);

  for (int e = 0; e <= 3; ++e)
    for (int great = 0; great <= 1; ++great) {
      setup(&s);
      element = e;
      effects = 0;
      CHARGE_AMOUNT = great ? 1.0f : .5f;
      EnMThunder_Init(&s.actor, &play);
      player.stateFlags2 = SPIN_FLAG;
      CHARGE(&s, &play);
      const u32 added = e == 1 ? FIRE : e == 2 ? ICE : e == 3 ? LIGHT : 0;
      CHECK(s.spinStyle.released &&
            FLAGS(&s.collider) == (s.spinStyle.originalFlags | added));
      CHECK(s.collider.dim.height == 40 && s.collider.dim.yShift == -20);
#ifdef HOST_MM
      CHECK(s.subtype == (great ? 0 : 1));
      CHECK(s.scaleTarget == (great ? 3 : 2));
      CHECK(s.collider.elem.atDmgInfo.damage == 1 && s.timer == 8);
#else
      CHECK(s.attackStrength == (great ? 0 : 1));
      CHECK(s.targetScale == (great ? 8 : 4));
      CHECK(s.followPlayerTimer == 8);
#endif
      Actor target = {0};
      DamageTable table;
      memset(&table, 4, sizeof(table));
      target.colChkInfo.damageTable = &table;
#ifdef HOST_MM
      table.attack[11] = 0xE1;
      table.attack[12] = 0x31;
      table.attack[13] = 0x41;
#else
      table.table[11] = 0xE1;
      table.table[12] = 0x31;
      table.table[13] = 0x41;
#endif
      target.id = ACTOR_EN_FIREFLY;
      const u8 result =
          DinFireSword_DamageEntry(&play, &target, INFO(&s.collider), ~0u, 4);
      CHECK((result & 15) == 4);
      CHECK(e == 0   ? result == 4
            : e == 1 ? (result >> 4) == 14
            : e == 2 ? (result >> 4) == 3
                     : 1);
      target.id = ACTOR_EN_DEKUBABA;
      CHECK(DinFireSword_DamageEntry(&play, &target, INFO(&s.collider),
                                     s.spinStyle.originalFlags, 4) == 4);
    }
  setup(&s);
  transformed = 1;
  element = 1;
  player.stateFlags2 = SPIN_FLAG;
  EnMThunder_Init(&s.actor, &play);
  CHECK(!s.spinStyle.eligible && s.spinStyle.element == 0);
  setup(&s);
  Actor foreign = {0};
  s.actor.parent = &foreign;
  element = 1;
  player.stateFlags2 = SPIN_FLAG;
  EnMThunder_Init(&s.actor, &play);
  CHECK(!s.spinStyle.eligible && s.spinStyle.element == 0);
  test_optional_beam(&s);
  puts("PASS native spin gates, independent styles, release snapshots, exact "
       "collider ownership and damage parity");
  return 0;
}
