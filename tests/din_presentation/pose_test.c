// Compile with cc -std=c11 pose_test.c -lm. Only the host structs are
// simulated.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
typedef int16_t s16;
typedef struct {
  s16 x, y, z;
} Vec3s;
typedef struct {
  Vec3s jointPos;
} LodLimb;
typedef struct {
  float yx, yy, yz, yw, wx, wy, wz, ww;
} MtxF;
typedef struct {
  struct {
    Vec3s *jointTable;
    int limbCount;
  } skelAnime;
  struct {
    struct {
      float y;
    } scale;
  } actor;
  int csAction, heldItemAction, itemAction, rightHandType, stateFlags1,
      meleeWeaponState, otherForm;
} Player;
typedef struct {
  Player *player;
  struct {
    int state;
  } csCtx;
} PlayState;
enum {
  PLAYER_LIMB_MAX = 22,
  SEASONAL_IDLE_FIRST_ARM = 14,
  PLAYER_CSACTION_NONE = 0,
  CS_STATE_IDLE = 0,
  PLAYER_MODELTYPE_RH_CLOSED = 7,
  PLAYER_STATE1_CARRYING_ACTOR = 2048,
  DIN_TWO_HAND_SWORD = 1,
  PLAYER_IA_HAMMER,
  PLAYER_IA_DEKU_STICK,
  PLAYER_IA_ROD_FIRE,
  PLAYER_IA_ROD_ICE,
  PLAYER_IA_ROD_LIGHT
};
#define DIN_TWO_HAND_LIMB(ptr) (ptr)
#define GET_PLAYER(play) ((play)->player)
#define DIN_TWO_HAND_HUMAN(player) (!(player)->otherForm)
#include "../../combo/actors/DinPickup.h"
#include "../../combo/actors/DinTwoHandDraw.inc"

typedef struct {
  float offsetX, offsetY, offsetZ, rotX, rotY, rotZ, scale;
} ItemHandPose;
#include "../../combo/actors/DinHeld.h"

static void checkRods(void) {
  for (int adult = 0; adult < 2; adult++) {
    const char *path =
        adult
            ? "__OTR__objects/seasonal_outfits/din/adult/fall/gLinkAdultSkel"
            : "__OTR__objects/seasonal_outfits/din/child/summer/gLinkChildSkel";
    float y = 0, z = 0;
    assert(DinHeld_Palm(path, &y, &z));
    assert(y == (adult ? 505.f : 380.f) && z == (adult ? -130.f : -105.f));
    for (int i = 1; i <= 3; ++i) {
      const float scale = 0.005f * i;
      ItemHandPose p = {.rotX = 91, .scale = 0.12f};
      DinHeld_Wand(NULL, scale, &p);
      assert(p.rotX == 91);
      DinHeld_Wand(path, scale, &p);
      assert(p.rotX == 0 && p.rotY == 0 && p.rotZ == -90);
      assert(fabsf(p.offsetY - 45.5f * p.scale) < 0.0001f);
      assert(fabsf(-p.offsetX - y * scale) < 0.0001f &&
             fabsf(p.offsetZ + z * scale) < 0.0001f);
    }
  }
}

static void checkRigs(void) {
  Vec3s joints[22] = {[14] = {5449, -184, 25613}, {2617, 6490, -6736},
                      {9572, -11591, -18170},     {-4751, 396, -31947},
                      {3650, 4169, -11665},       {-1005, -2788, -13181}};
  Player p = {.skelAnime = {joints, 22},
              .actor.scale.y = 0.01f,
              .rightHandType = PLAYER_MODELTYPE_RH_CLOSED};
  PlayState play = {.player = &p};
  void *skeleton[21] = {0};
  LodLimb arms[6];
  for (size_t k = 0; k < sizeof(sDinTwoHandRigs) / sizeof(*sDinTwoHandRigs);
       k++) {
    const DinTwoHandRig *rig = &sDinTwoHandRigs[k];
    for (int i = 0; i < 6; i++) {
      memcpy(&arms[i].jointPos, rig->joints[i], sizeof(Vec3s));
      skeleton[13 + i] = &arms[i];
    }
    for (int action = DIN_TWO_HAND_SWORD; action <= PLAYER_IA_ROD_LIGHT;
         action++) {
      p.itemAction = p.heldItemAction = action;
      DinTwoHandDraw ready = {0}, attack = {0};
      DinTwoHand_Prepare(&play, &p, skeleton, joints, &ready);
      assert(ready.leadActive && ready.supportActive);
      p.meleeWeaponState = 1;
      DinTwoHand_Prepare(&play, &p, skeleton, joints, &attack);
      assert(!attack.leadActive &&
             !memcmp(attack.arm, joints + 14, 3 * sizeof(Vec3s)));
      p.meleeWeaponState = 0;
    }
    DinTwoHandDraw skip = {0};
    p.csAction = 1;
    DinTwoHand_Prepare(&play, &p, skeleton, joints, &skip);
    p.csAction = 0;
    p.otherForm = 1;
    DinTwoHand_Prepare(&play, &p, skeleton, joints, &skip);
    p.otherForm = 0;
    p.itemAction = p.heldItemAction = 0;
    DinTwoHand_Prepare(&play, &p, skeleton, joints, &skip);
    p.itemAction = p.heldItemAction = DIN_TWO_HAND_SWORD;
    arms[0].jointPos.x++;
    DinTwoHand_Prepare(&play, &p, skeleton, joints, &skip);
    assert(!skip.leadActive && !skip.supportActive);
  }
}

int main(void) {
  checkRods();
  checkRigs();
  assert(!DinPresentation_Seasonal(NULL));
  assert(!DinPresentation_Seasonal("objects/object_link_boy/gLinkAdultSkel"));
  assert(DinPresentation_Seasonal(
      "__OTR__objects/seasonal_outfits/din/child/summer/gLinkChildSkel"));
  for (int pitch = -3; pitch <= 3; pitch++) {
    MtxF m = {.yy = 2, .yz = pitch * 0.1f, .wz = 0.25f, .ww = 100};
    for (int frame = 0; frame <= 200; ++frame) {
      float y = 20 + frame * 0.095f;
      DinPickupFit f = DinPickup_Fit(&m, 0, y, 0);
      assert(f.lower >= 0 && f.lower <= 9 && f.scale >= 0.6f && f.scale <= 1);
      if (y < 25)
        assert(f.scale == 1 && f.lower == 0);
      for (int i = 0; i < 360; i += 5) {
        float t = i * 0.01745329252f;
        float top = y - f.lower + 11.5f * f.scale * cosf(t),
              z = 11.5f * f.scale * sinf(t);
        assert((top * m.yy + z * m.yz) / (m.ww + z * m.wz) <= 0.76001f);
      }
    }
    assert(DinPickup_Fit(&m, 0, 1000, 0).lower <= 9);
    m.ww = -1;
    assert(DinPickup_Fit(&m, 0, 1000, 0).lower == 0);
  }
  puts("PASS Din arm selection, swing isolation and projected pickup bounds");
}
