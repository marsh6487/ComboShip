#include <assert.h>
#include <limits.h>
#include <stdio.h>

#include "combo/gameplay/MedallionAppearance.h"

int main(void) {
    static const int materials[] = {0, 1, 2, 3, 5, 6, 10};
    /* These are persistent save IDs, not runtime material IDs. */
    assert(MEDALLION_APPEARANCE_NONE == 0);
    assert(MEDALLION_APPEARANCE_WATER == 1);
    assert(MEDALLION_APPEARANCE_LIGHT == 2);
    assert(MEDALLION_APPEARANCE_SPIRIT == 3);
    assert(MEDALLION_APPEARANCE_WIND == 4);
    assert(MEDALLION_APPEARANCE_SHADOW == 5);
    assert(MEDALLION_APPEARANCE_FIRE == 6);
    assert(MEDALLION_COSMETIC_NO_EYE_FLAMES == 1u);
    assert(MEDALLION_COSMETIC_NO_FOOTSTEPS == 2u);
    assert(MEDALLION_COSMETIC_FLAGS_MASK == 3u);

    /* All 64 legitimate combinations of owned medallions, and every saved
     * byte value (including corruption or newer unrecognized selections).
     * A nonlocal/nonhuman body or any active gameplay form always wins. */
    for (int selected = -1; selected < 256; ++selected) {
        unsigned bit = selected >= 1 && selected <= 6 ? 1u << (selected - 1) : 0;
        int material = selected >= 0 && selected <= 6 ? materials[selected] : 0;
        assert(MedallionAppearance_MaskFor(selected) == bit);
        assert(MedallionAppearance_Material(selected) == material);
        for (unsigned mask = 0; mask < 64; ++mask) {
            int owned = (bit & mask) ? selected : 0;
            assert(MedallionAppearance_Resolve(selected, mask) == owned);
            /* Unknown ownership bits can't unlock any appearance. */
            assert(MedallionAppearance_Resolve(selected, mask | ~63u) == owned);
            for (int human = 0; human <= 1; ++human) {
                for (int active = 0; active <= 1; ++active) {
                    int visible = MedallionAppearance_ResolveVisible(selected, mask, human, active);
                    assert(visible == (human && !active ? owned : 0));
                    for (unsigned flags = 0; flags <= MEDALLION_COSMETIC_FLAGS_MASK; ++flags) {
                        int water = visible == MEDALLION_APPEARANCE_WATER &&
                                    !(flags & MEDALLION_COSMETIC_NO_FOOTSTEPS);
                        assert(MedallionAppearance_UsesWaterFootsteps(visible, flags) == water);
                    }
                }
            }
        }
    }

    assert(MedallionAppearance_MaskFor(INT_MIN) == 0);
    assert(MedallionAppearance_MaskFor(INT_MAX) == 0);
    assert(MedallionAppearance_Resolve(INT_MIN, UINT_MAX) == MEDALLION_APPEARANCE_NONE);
    assert(MedallionAppearance_Resolve(INT_MAX, UINT_MAX) == MEDALLION_APPEARANCE_NONE);
    /* Gameplay override is transient: restoring the resolved appearance
     * after it ends does not require rewriting the saved selection. */
    for (int selected = 1; selected <= 6; ++selected) {
        unsigned mask = MedallionAppearance_MaskFor(selected);
        assert(MedallionAppearance_ResolveVisible(selected, mask, 1, 0) == selected);
        assert(MedallionAppearance_ResolveVisible(selected, mask, 1, 1) == MEDALLION_APPEARANCE_NONE);
        assert(MedallionAppearance_ResolveVisible(selected, mask, 1, 0) == selected);
    }

    puts("PASS all ownership/selection/visibility/material/footstep combinations");
    return 0;
}
