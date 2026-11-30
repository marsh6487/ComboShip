#include "combo/render/SpinAttackAccents.h"
#include "combo/render/SpinAttackStyleResources.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

int main() {
  CwSpinAccentParticle p[CW_SPIN_ACCENT_MAX], other[CW_SPIN_ACCENT_MAX];
  assert(CwSpinAccents_Build(0, 1, 0, 1, p, CW_SPIN_ACCENT_MAX) == 0);
  assert(CwSpinAccents_Build(255, 1, 0, 1, p, CW_SPIN_ACCENT_MAX) == 0);
  assert(CwSpinAccents_Build(1, 1, 0, 0, p, CW_SPIN_ACCENT_MAX) == 0);
  assert(CwSpinAccents_Build(1, 1, NAN, 1, p, CW_SPIN_ACCENT_MAX) == 0);
  assert(CwSpinAccents_Build(1, 1, 0, 1, nullptr, CW_SPIN_ACCENT_MAX) == 0);
  for (unsigned element = 1; element <= 3; ++element) {
    assert(CwSpinAccents_Build(element, 0, 0.2f, 1, p, CW_SPIN_ACCENT_MAX) == 18);
    assert(CwSpinAccents_Build(element, 1, 0.2f, 1, p, CW_SPIN_ACCENT_MAX) == 32);
    assert(CwSpinAccents_Build(element, 1, 0.2f, 1, other, CW_SPIN_ACCENT_MAX) == 32);
    assert(std::memcmp(p, other, sizeof(p)) == 0);
    CwSpinAccents_Build(element, 1, 0.7f, 1, other, CW_SPIN_ACCENT_MAX);
    assert(std::memcmp(p, other, sizeof(p)) != 0);
    CwSpinAccents_Build(element, 1, 0.2f, 0.25f, other, CW_SPIN_ACCENT_MAX);
    for (unsigned i = 0; i < CW_SPIN_ACCENT_MAX; ++i) {
      assert(std::isfinite(p[i].x) && std::isfinite(p[i].y) &&
             std::isfinite(p[i].z));
      assert(std::hypot(p[i].x, p[i].z) < 2400.0f &&
             std::fabs(p[i].y) < 1600.0f);
      assert(other[i].a < p[i].a && p[i].size > 0);
    }
    assert(CwSpinAccents_Build(element, 1, 0.2f, 1, p, 3) == 3);
  }
  for (int style = 1; style < 8; ++style) {
    for (int great = 0; great <= 1; ++great) {
      const auto resources =
          CwSpinStyle_Resources((CwSpinStyle)style, 0, great);
      assert(resources.charge && resources.disk && resources.cylinder);
      assert(resources.burstTex[0] && resources.burstTex[1]);
    }
  }
  assert(CwSpinStyle_Resources(CW_SPIN_STYLE_NATIVE, 0, 0).disk == nullptr);
  for (unsigned element = 1; element <= 3; ++element) {
    const auto material =
        CwSpinStyle_Resources(CW_SPIN_STYLE_NATIVE, element, 0);
    assert(material.disk == nullptr && material.burstTex[0] &&
           material.chargeTex[0]);
  }
  std::puts("PASS bounded deterministic elemental accents and complete "
            "eight-style recipes");
}
