/* Exercise the actual private player helper with deliberately small stand-ins
 * for the host context; real quest-bit interpretation is covered by source
 * integration tests and by each gameplay form's existing native tests. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "combo/gameplay/MedallionAppearance.h"

typedef struct Player {
    int human;
    unsigned gameplayForms;
} Player;
typedef struct PlayState {
    Player* localPlayer;
} PlayState;
#define GET_PLAYER(play) ((play)->localPlayer)
#define GAMEMODE_NORMAL 0
static struct {
    int gameMode;
    int fileNum;
} gSaveContext;
static PlayState* gPlayState;
typedef struct NeiSaveData {
    uint8_t medallionAppearance;
    uint8_t medallionCosmeticFlags;
} NeiSaveData;
static NeiSaveData save;
static unsigned owned;
static NeiSaveData* Nei_Save(void) { return &save; }
static int HydroHuman(Player* p) { return p->human; }
#define HOST_FORM(name, active, appearance) \
    static int name##Owned(void) { return (owned & MedallionAppearance_MaskFor(appearance)) != 0; } \
    static int active(Player* p) { return (p->gameplayForms & MedallionAppearance_MaskFor(appearance)) != 0; }
HOST_FORM(Hydro, Hydromancer_IsActive, MEDALLION_APPEARANCE_WATER)
HOST_FORM(Luminary, LuminaryActive, MEDALLION_APPEARANCE_LIGHT)
HOST_FORM(Soulweaver, SoulweaverActive, MEDALLION_APPEARANCE_SPIRIT)
HOST_FORM(Zephyr, ZephyrActive, MEDALLION_APPEARANCE_WIND)
HOST_FORM(Nightstalker, NightstalkerActive, MEDALLION_APPEARANCE_SHADOW)
HOST_FORM(Pyreborn, PyrebornActive, MEDALLION_APPEARANCE_FIRE)
#include "combo/gameplay/medallion/MedallionCosmeticPlayer.inc"

int main(void) {
    Player local = {1, 0}, remote = {1, 0};
    PlayState play = {&local};
    gPlayState = &play;
    for (int selected = 0; selected <= 7; ++selected) {
        save.medallionAppearance = selected;
        for (unsigned flags = 0; flags < 4; ++flags) {
            save.medallionCosmeticFlags = flags;
            NeiSaveData original = save;
            for (owned = 0; owned < 64; ++owned) {
                int expected = MedallionAppearance_Resolve(selected, owned);
                assert(MedallionCosmeticAppearance(&play, &local) == expected);
                assert(MedallionCosmeticAppearance(NULL, &local) == 0);
                assert(MedallionCosmeticAppearance(&play, NULL) == 0);
                assert(MedallionCosmeticAppearance(&play, &remote) == 0);
                assert(MedallionCosmeticWaterSteps(&remote) == 0);
                assert(MedallionCosmeticWaterSteps(NULL) == 0);
                assert(MedallionCosmeticWaterSteps(&local) ==
                       (expected == 1 && !(flags & MEDALLION_COSMETIC_NO_FOOTSTEPS)));
                for (int form = 1; form <= 6; ++form) {
                    local.gameplayForms = MedallionAppearance_MaskFor(form);
                    assert(MedallionCosmeticAppearance(&play, &local) == 0);
                    assert(MedallionCosmeticWaterSteps(&local) == 0);
                    local.gameplayForms = 0;
                    assert(MedallionCosmeticAppearance(&play, &local) == expected);
                }
                local.human = 0;
                assert(MedallionCosmeticAppearance(&play, &local) == 0);
                assert(MedallionCosmeticWaterSteps(&local) == 0);
                local.human = 1;
                for (int slot = -1; slot <= 4; ++slot) {
                    gSaveContext.fileNum = slot;
                    assert(MedallionCosmeticAppearance(&play, &local) == (slot >= 0 && slot < 3 ? expected : 0));
                }
                gSaveContext.fileNum = 0;
                gSaveContext.gameMode = 1;
                assert(MedallionCosmeticAppearance(&play, &local) == 0);
                gSaveContext.gameMode = GAMEMODE_NORMAL;
                gPlayState = NULL;
                assert(MedallionCosmeticWaterSteps(&local) == 0);
                gPlayState = &play;
                assert(memcmp(&save, &original, sizeof(save)) == 0);
            }
        }
    }
    puts("PASS actual shared native cosmetic helper: all active forms, remote/nonhuman/invalid contexts, read-only save state");
    return 0;
}
