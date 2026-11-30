"""Exercise native Zora locomotion and 2Ship adult sword-contact routing."""
import os
from pathlib import Path
import subprocess
import tempfile

from run_presentation_tests import function

ROOT = Path(__file__).resolve().parents[2]


def test_mm(directory):
    source = (ROOT / "mm/src/overlays/actors/ovl_player_actor/z_player.c").read_text()
    selectors = source[source.index("typedef enum ZoraLocomotionSlot"):source.index("/**\n * Get the appropriate Idle")]
    selectors += function(source, "Player_GetIdleAnim") + "\n" + function(source, "func_8082EEE0")
    assert "Player_SelectAdultSwordContact(" in function(source, "func_8083AF30")
    assert "Player_GetWalkAnim(this)" in function(source, "func_8083F57C")
    assert "Player_GetWalkAnim(this)" in function(source, "func_8083F358")
    assert "Player_GetRunAnim(this)" in function(source, "func_8083A794")
    assert "ZORA_LOCOMOTION_IDLE" in function(source, "Player_GetIdleAnim")
    assert "ZoraLocomotion" not in function(source, "func_8083B73C")
    assert "gPlayerAnim_link_swimer_swim" in function(source, "func_8083B73C")
    fixture = r'''
#include <assert.h>
#include <string.h>
#include "global.h"
#include "2s2h/BenPort.h"
#include "combo/actors/LinkLocomotion.h"
#include "combo/actors/ZeldaRun.h"
#include "combo/actors/ZoraLocomotion.h"
#include "mods/forms/custom_forms.h"
#include "mods/items/logic/adult_link_render.h"
#include "mods/pak_loader/pak_loader.h"
#include "objects/gameplay_keep/gameplay_keep.h"

static PlayState play;
PlayState* gPlayState = &play;
static bool adult, alt, hasContact, customForm, selectedModel, seasonalModel;
static unsigned contactLookups;
static const char* contactPaths[] = {
    "__OTR__objects/object_link_boy/AdultDinV6/SwordContact/wait_long",
    "__OTR__objects/object_link_boy/AdultDinV6/SwordContact/walk_long",
    "__OTR__objects/object_link_boy/AdultDinV6/SwordContact/run_long",
};

s32 AdultLink_IsActive(void) { return adult; }
s32 CustomForms_ActiveForm(void) { return customForm ? CUSTOM_FORM_NONE + 1 : CUSTOM_FORM_NONE; }
u8 PakLoader_HasActiveModel(void) { return selectedModel; }
const char* PakLoader_GetSeasonalSkeletonPath(void) { return seasonalModel ? "seasonal-skeleton" : NULL; }
bool ResourceMgr_IsAltAssetsEnabled(void) { return alt; }
PlayerAnimationHeader* BossRemains_GetOdolwaIdleAnim(void) { return NULL; }
uint8_t ResourceMgr_FileAltExists(const char* path) {
    for (int i = 0; i < 3; ++i) {
        if (strcmp(path, contactPaths[i]) == 0) {
            ++contactLookups;
            return hasContact;
        }
    }
    assert(!"Unexpected Adult Din contact path");
    return 0;
}

PlayerAnimationHeader* D_8085BE84[PLAYER_ANIMGROUP_MAX][PLAYER_ANIMTYPE_MAX];
static PlayerAnimationHeader stock, zeldaRun;
static PlayerAnimationHeader customIdle = { { 35 } }, customWalk = { { 29 } }, customRun = { { 20 } };
static PlayerAnimationHeader privateWalk = { { 29 } }, privateRun = { { 20 } };
static int loads;
static bool packHasRun;
static bool privateEnabled;

PlayerAnimationHeader* ResourceMgr_LoadPlayerAnimAsHeaderInPlaceResampled(const char* path, uint8_t stripY,
                                                                        int16_t frames) {
    ++loads;
    assert(!stripY);
    if (strcmp(path, ZORA_LOCOMOTION_IDLE_PATH) == 0) {
        assert(frames == 0);
        return &customIdle;
    }
    if (strcmp(path, ZORA_LOCOMOTION_WALK_PATH) == 0) {
        assert(frames == 29);
        return &customWalk;
    }
    assert(strcmp(path, ZORA_LOCOMOTION_RUN_PATH) == 0 && frames == 20);
    return packHasRun ? &customRun : NULL;
}

void* ZeldaRun_Select(Player* player, void* original) {
    return player->transformation == PLAYER_FORM_HUMAN && original == &stock ? &zeldaRun : original;
}

void* LinkLocomotion_SelectPrivate(Player* player, void* original, int run) {
    return privateEnabled && player->transformation == PLAYER_FORM_HUMAN && original == &stock
               ? (run ? &privateRun : &privateWalk)
               : original;
}

int ResourceMgr_OTRSigCheck(char* data) {
    return data && strncmp(data, "__OTR__", 7) == 0;
}
''' + selectors + r'''
int main(int argc, char** argv) {
    packHasRun = argc > 1;
    Player player = { 0 };
    player.actor.id = ACTOR_PLAYER;
    player.skelAnime.limbCount = PLAYER_LIMB_MAX;
    D_8085BE84[PLAYER_ANIMGROUP_walk][0] = &stock;
    D_8085BE84[PLAYER_ANIMGROUP_run][0] = &stock;
    D_8085BE84[PLAYER_ANIMGROUP_damage_run][0] = &stock;
    player.transformation = PLAYER_FORM_HUMAN;
    assert(Player_GetWalkAnim(&player) == &stock);
    assert(Player_GetRunAnim(&player) == &zeldaRun);
    privateEnabled = true;
    assert(Player_GetWalkAnim(&player) == &privateWalk);
    assert(Player_GetRunAnim(&player) == &privateRun);
    player.transformation = PLAYER_FORM_ZORA;
    player.actor.id = ACTOR_EN_TEST3;
    assert(Player_GetWalkAnim(&player) == &stock);
    player.actor.id = ACTOR_PLAYER;
    --player.skelAnime.limbCount;
    assert(Player_GetWalkAnim(&player) == &stock && loads == 0);
    ++player.skelAnime.limbCount;
    assert(Player_GetWalkAnim(&player) == &customWalk);
    assert(Player_SelectZoraLocomotionAnim(&player, ZORA_LOCOMOTION_IDLE, &stock) == &customIdle);
    assert(Player_IdleAnimEquals(&customIdle, &customIdle));
    assert(!Player_IdleAnimEquals(&customIdle, &stock));
    player.unk_B64 = 1;
    assert(func_8082EEE0(&player) == &stock && loads == 2);
    player.unk_B64 = 0;
    PlayerAnimationHeader* expectedRun = packHasRun ? &customRun : &stock;
    assert(func_8082EEE0(&player) == expectedRun && loads == 3);
    assert(Player_GetWalkAnim(&player) == &customWalk && loads == 3);
    assert(Player_GetRunAnim(&player) == expectedRun && loads == 3);

    player.transformation = PLAYER_FORM_HUMAN;
    player.heldItemId = ITEM_SWORD_BGS;
    play.actorCtx.actorLists[ACTORCAT_PLAYER].first = &player.actor;
    PlayerAnimationHeader* native[] = {
        (PlayerAnimationHeader*)&gPlayerAnim_link_fighter_wait_long,
        (PlayerAnimationHeader*)&gPlayerAnim_link_fighter_walk_long,
        (PlayerAnimationHeader*)&gPlayerAnim_link_fighter_run_long,
    };
    D_8085BE84[PLAYER_ANIMGROUP_wait][0] = native[0];
    D_8085BE84[PLAYER_ANIMGROUP_walk][0] = native[1];
    D_8085BE84[PLAYER_ANIMGROUP_run][0] = native[2];
    alt = hasContact = true;
    assert(Player_GetIdleAnim(&player) == native[0] && contactLookups == 0);
    adult = true;
    assert(!strcmp((const char*)Player_GetIdleAnim(&player), contactPaths[0]));
    assert(!strcmp((const char*)Player_GetWalkAnim(&player), contactPaths[1]));
    assert(!strcmp((const char*)Player_GetRunAnim(&player), contactPaths[2]));
    assert(contactLookups == 3);
    hasContact = false;
    assert(Player_GetRunAnim(&player) == native[2] && contactLookups == 4);
    hasContact = true;
    alt = false;
    assert(Player_GetWalkAnim(&player) == native[1]);
    alt = true;
    seasonalModel = true;
    assert(Player_GetRunAnim(&player) == native[2]);
    seasonalModel = false;
    selectedModel = true;
    assert(Player_GetRunAnim(&player) == native[2]);
    selectedModel = false;
    customForm = true;
    assert(Player_GetIdleAnim(&player) == native[0]);
    customForm = false;
    player.heldItemId = ITEM_SWORD_GREAT_FAIRY;
    assert(Player_GetRunAnim(&player) == native[2]);
    player.heldItemId = ITEM_SWORD_BGS;
    Player other = player;
    assert(Player_GetWalkAnim(&other) == native[1]);
    assert(contactLookups == 4);
}
'''
    path = directory / "mm_locomotion.c"
    path.write_text(fixture)
    binary = directory / "mm_locomotion"
    includes = ["-I" + str(ROOT / path) for path in
                (".", "mm/include", "mm/src", "mm", "mm/assets", "mm/2s2h", "libultraship/include")]
    subprocess.run([os.environ.get("CC", "cc"), "-std=gnu11", "-DF3DEX_GBI_2", "-DCONTROLLERBUTTONS_T=uint32_t",
                    "-DLOG_LEVEL_GAME_PRINTS=0", "-Wno-incompatible-pointer-types",
                    *includes, str(path), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
    subprocess.run([str(binary), "run-present"], check=True)


def test_oot(directory):
    source = (ROOT / "soh/mods/transformation_masks/mm_player_form.cpp").read_text()
    for slot in ("IDLE", "WALK", "RUN"):
        assert "MmForm_LoadLocomotionAnim(form, ZORA_LOCOMOTION_" + slot + "_PATH" in source
    fixture = r'''
#include <cassert>
#include <cstring>
#include "z64animation.h"
#include "mods/anim_translator/mm_anim_loader.h"
#include "mods/transformation_masks/transformation_masks.h"
#include "combo/actors/ZoraLocomotion.h"

static LinkAnimationHeader custom = { { 10 } }, shortClip = { { 1 } }, stock;
static int loads;
LinkAnimationHeader* ResourceMgr_LoadPlayerAnimAsHeaderInPlace(const char* path, u8 stripY) {
    ++loads;
    assert(!stripY);
    if (strcmp(path, ZORA_LOCOMOTION_IDLE_PATH) == 0) {
        return &custom;
    }
    return strcmp(path, ZORA_LOCOMOTION_WALK_PATH) == 0 ? &shortClip : nullptr;
}

LinkAnimationHeader* MmAnim_LoadByPath(const char* path, s16 frames, u8 limbs) {
    assert(strcmp(path, "stock") == 0 && frames == 17 && limbs == 22);
    return &stock;
}
''' + function(source, "MmForm_LoadLocomotionAnim") + r'''
int main() {
    assert(MmForm_LoadLocomotionAnim(MM_PLAYER_FORM_GORON, ZORA_LOCOMOTION_IDLE_PATH, "stock", 17, 22) == &stock);
    assert(loads == 0);
    assert(MmForm_LoadLocomotionAnim(MM_PLAYER_FORM_ZORA, ZORA_LOCOMOTION_IDLE_PATH, "stock", 17, 22) == &custom);
    assert(MmForm_LoadLocomotionAnim(MM_PLAYER_FORM_ZORA, ZORA_LOCOMOTION_WALK_PATH, "stock", 17, 22) == &stock);
    assert(MmForm_LoadLocomotionAnim(MM_PLAYER_FORM_ZORA, ZORA_LOCOMOTION_RUN_PATH, nullptr, 17, 22) == nullptr);
    assert(loads == 3);
}
'''
    path = directory / "oot_locomotion.cpp"
    path.write_text(fixture)
    binary = directory / "oot_locomotion"
    includes = ["-I" + str(ROOT / path) for path in
                (".", "soh/include", "soh", "soh/src", "libultraship/include")]
    subprocess.run([os.environ.get("CXX", "c++"), "-std=gnu++20", "-DF3DEX_GBI_2", *includes, str(path),
                    "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="zora-locomotion-") as temp:
        test_mm(Path(temp))
        test_oot(Path(temp))
    print("PASS Zora locomotion in both games and 2Ship adult Biggoron contact routing and fallbacks")
