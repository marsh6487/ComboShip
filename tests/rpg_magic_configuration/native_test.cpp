#include "../../combo/rando/RpgMagicConfig.h"

#include <cassert>
#include <cstdint>
#include <cstdio>

int main() {
  assert(ComboRpgMagic_FinalCapacity(0, false, false) == 96);
  assert(ComboRpgMagic_FinalCapacity(0, true, false) == 100);
  assert(ComboRpgMagic_FinalCapacity(0, false, true) == 144);
  assert(ComboRpgMagic_FinalCapacity(0, true, true) == 148);
  for (int index = 1; index <= 169; ++index) {
    for (int adjustable = 0; adjustable <= 1; ++adjustable) {
      for (int native = 0; native <= 1; ++native) {
        const int cap = ComboRpgMagic_FinalCapacity(index, adjustable, native);
        const int stat = ComboRpgMagic_StatTotal(index, adjustable, native);
        assert(cap == 71 + index && cap == stat + native * 48);
        for (int pool = 1; pool <= 100; ++pool) {
          for (int requested = 1; requested <= 100; ++requested) {
            int req =
                ComboRpgMagic_EffectiveRequired(requested, pool, stat, true);
            assert(req >= 1 && req <= pool && req <= stat && req <= requested);
            assert(ComboRpgMagic_EffectiveRequired(requested, pool, stat,
                                                   false) == requested);
          }
        }
      }
    }
  }
  assert(ComboRpgMagic_FinalCapacity(255, false, false) == 240);
  assert(ComboRpgMagic_EffectiveRequired(8, 4, 96, true) == 4);
  assert(ComboRpgMagic_EffectiveRequired(100, 100, 24, true) == 24);
  assert(ComboRpgMagic_EffectiveRequired(8, 4, 96, false) == 8);
  puts("RPG magic configuration: all slider, native and pool combinations "
       "passed.");
}
