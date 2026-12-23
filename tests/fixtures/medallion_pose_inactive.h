#pragma once

/*
 * Boundaries for extracted native limb-draw tests which never activate these
 * medallion forms. Ordinary limb rotations must remain unchanged. Active pose
 * behavior is tested by the dedicated Zephyr, Nightstalker and Pyreborn suites.
 * Include in exactly one fixture translation unit.
 */
#ifdef __cplusplus
extern "C" {
#endif

void Zephyr_PoseLimb(Player *p, int limb, Vec3s *rot) {
  (void)p;
  (void)limb;
  (void)rot;
}

void Nightstalker_PoseLimb(Player *p, int limb, Vec3s *rot) {
  (void)p;
  (void)limb;
  (void)rot;
}

void Pyreborn_PoseLimb(Player *p, int limb, Vec3s *rot) {
  (void)p;
  (void)limb;
  (void)rot;
}

#ifdef __cplusplus
}
#endif
