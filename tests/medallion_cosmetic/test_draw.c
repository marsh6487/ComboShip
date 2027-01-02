/* Do not replace the draw macros: capture their actual OPA/XLU command IDs.
 * This checks scoping, not the rendered shader or the real GPU. */
#include <assert.h>
#include <stdio.h>
#define MEDALLION_EYES_OPA 0x100
#define MEDALLION_EYES_XLU 0x200
#define gSPHydromancerMaterial(packet, material) (*(packet) = (material))
#include "combo/render/MedallionCosmeticDraw.h"

int main(void) {
    for (int form = MEDALLION_APPEARANCE_WATER; form <= MEDALLION_APPEARANCE_FIRE; ++form) {
        for (unsigned flags = 0; flags <= MEDALLION_COSMETIC_FLAGS_MASK; ++flags) {
            int opaBuf[] = {-1, -1, -1}, xluBuf[] = {-1, -1, -1};
            int* opa = opaBuf;
            int* xlu = xluBuf;
            int material = MedallionAppearance_Material(form);
            int opaTag = flags & MEDALLION_COSMETIC_NO_EYE_FLAMES ? 0 : MEDALLION_EYES_OPA;
            int xluTag = flags & MEDALLION_COSMETIC_NO_EYE_FLAMES ? 0 : MEDALLION_EYES_XLU;
            MedallionCosmetic_Push(opa, xlu, material, flags);
            assert(opa == opaBuf + 1 && xlu == xluBuf + 1);
            assert(opaBuf[0] == (opaTag | material) && xluBuf[0] == (xluTag | material));
            MedallionCosmetic_Pop(opa, xlu, flags);
            assert(opa == opaBuf + 2 && xlu == xluBuf + 2);
            assert(opaBuf[1] == opaTag && xluBuf[1] == xluTag);
            assert(opaBuf[2] == -1 && xluBuf[2] == -1);
        }
    }
    puts("PASS actual draw macros: paired streams, all six materials, eye flame toggle and reset");
    return 0;
}
