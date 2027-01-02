"""Run the real sword actor, native scripts, age handoff and player placement.

Game state/resource/graphics boundaries are supplied by a small engine fixture.
Only unrelated translation-unit dependencies are omitted; the tested function
bodies are copied verbatim from production, as in the audio runtime tests.
"""
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]
ACTOR = ROOT / "soh/src/overlays/actors/ovl_Bg_Toki_Swd"


def functions(source, names=None):
    pattern = r"^(?:static[ \t]+)?[A-Za-z_][\w *]*[ \t]+(\w+)\s*\([^;{}]*\)\s*\{"
    found = {}
    for match in re.finditer(pattern, source, re.M):
        if names is not None and match[1] not in names:
            continue
        start = match.start()
        pos = match.end()
        depth = 1
        while depth:
            depth += (source[pos] == "{") - (source[pos] == "}")
            pos += 1
        found[match[1]] = source[start:pos]
    return found


def without_includes(source):
    return re.sub(r"^#include[^\n]*\n", "", source, flags=re.M)


def block_from(source, start):
    pos = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[pos] == "{") - (source[pos] == "}")
        pos += 1
    return source[start:pos]


def struct_typedef(source, name):
    return re.search(r"typedef struct(?:\s+\w+)?\s*\{[^{}]*\}\s*" + name + r";", source, re.S)[0]


def trade_reconciliation():
    """Real dependency closure for the load-time Rito migration."""
    trade = (ROOT / "soh/mods/items/logic/trade_items.c").read_text()
    equipment = (ROOT / "soh/mods/extended_equipment.h").read_text()
    # Keep the native item ID without importing unrelated equipment state into
    # the pedestal engine fixture, which supplies its own equipment boundary.
    result = re.search(r"^#define ITEM_EXT_BOOTS_2[^\n]*", equipment, re.M)[0] + "\n"
    result += trade[trade.index("#define TRADE_ADULT_COUNT"):trade.index("s32 TradeAdult_Count(")]
    bodies = functions(trade)
    return result + "\n".join(bodies[name] for name in (
        "TradeAdult_IndexOfItem", "TradeAdult_IsConsumedIndex", "TradeAdult_ReconcileConsumed")) + "\n"


def main():
    with tempfile.TemporaryDirectory(prefix="soh-time-pedestal-") as directory:
        build = pathlib.Path(directory)
        (build / "libultraship").mkdir()
        (build / "libultraship/libultra.h").write_text("#pragma once\n")
        # Use the real cylinder types, initialization and OC displacement. The
        # previous empty collision boundary could not reveal a solid sword
        # pushing Link away from the small authored stump top.
        math_header = (ROOT / "soh/include/z64math.h").read_text()
        actor_header = (ROOT / "soh/include/z64actor.h").read_text()
        collision_types = "\n".join(struct_typedef(math_header, name) for name in
                                    ("Sphere16", "Plane", "TriNorm", "Cylinder16", "Cylinderf", "Linef"))
        collision_types += '\n#include "z64collision_check.h"\n'
        collision_types += "\n".join(struct_typedef(actor_header, name) for name in
                                    ("DamageTable", "CollisionCheckInfoInit", "CollisionCheckInfo"))
        collision_types += "\n" + struct_typedef((ROOT / "soh/include/z64.h").read_text(), "CollisionCheckContext")
        (build / "time_pedestal_collision_types.h").write_text(collision_types)
        (build / "time_pedestal_actor.h").write_text(without_includes((ACTOR / "z_bg_toki_swd.h").read_text()))
        actor_source = (ACTOR / "z_bg_toki_swd.c").read_text()
        source = functions(actor_source)
        actor_body = "\n".join(body[:body.index("{")] + ";" for body in source.values())
        actor_body += "\nstatic int sInitChain[1];\n"
        for name in ("sCylinderInit", "sColChkInfoInit"):
            actor_body += re.search(r"static [\w]+ " + name + r" = \{.*?\};", actor_source, re.S)[0] + "\n"
        arrival_state = re.search(r"static struct \{.*?\} sTimePedestalArrival;", actor_source, re.S)
        if arrival_state:
            actor_body += arrival_state[0] + "\n"
        actor_body += "\n".join(source.values())
        actor_constants = re.findall(r"^#define TIME_PEDESTAL_\w+_FRAMES \d+", actor_source, re.M)
        (build / "actor.c").write_text('#include "time_pedestal_fixture.h"\n' + "\n".join(actor_constants) +
                                       "\n" + actor_body)
        collision_source = (ROOT / "soh/src/code/z_collision_check.c").read_text()
        collision = functions(collision_source)
        collision_names = ["Collider_InitBase", "Collider_DestroyBase", "Collider_SetBase",
                           "Collider_InitTouch", "Collider_DestroyTouch", "Collider_SetTouch",
                           "Collider_InitBump", "Collider_DestroyBump", "Collider_SetBump",
                           "Collider_InitInfo", "Collider_DestroyInfo", "Collider_SetInfo",
                           "Collider_InitCylinderDim", "Collider_DestroyCylinderDim", "Collider_SetCylinderDim",
                           "Collider_InitCylinder", "Collider_DestroyCylinder", "Collider_SetCylinder",
                           "Collider_UpdateCylinder", "CollisionCheck_SetInfo", "CollisionCheck_GetMassType",
                           "CollisionCheck_SetOCvsOC", "CollisionCheck_OC_CylVsCyl", "CollisionCheck_Incompatible"]
        collision_body = functions((ROOT / "soh/src/code/z_lib.c").read_text())["Math_Vec3s_ToVec3f"] + "\n"
        collision_math = functions((ROOT / "soh/src/code/sys_math3d.c").read_text())
        collision_body += "\n".join(collision_math[name] for name in
                                    ("Math3D_CylOutsideCylDist", "Math3D_CylOutsideCyl")) + "\n"
        collision_body += re.search(r"typedef enum \{[^{}]*\} ColChkMassType;", collision_source, re.S)[0] + "\n"
        collision_body += "\n".join(collision[name] for name in collision_names)
        player_source = (ROOT / "soh/src/overlays/actors/ovl_player_actor/z_player.c").read_text()
        collision_body += "\n" + re.search(r"static ColliderCylinderInit D_80854624 = \{.*?\};", player_source, re.S)[0]
        collision_body += "\nvoid Fixture_InitPlayerCollision(PlayState* play, ColliderCylinder* collider) {\n"
        collision_body += "Collider_InitCylinder(play, collider);\n"
        collision_body += "Collider_SetCylinder(play, collider, &GET_PLAYER(play)->actor, &D_80854624);\n}\n"
        (build / "collision.c").write_text('#include "time_pedestal_fixture.h"\n' + collision_body)
        offers = functions((ROOT / "soh/src/code/z_actor.c").read_text())
        (build / "offers.c").write_text('#include "time_pedestal_fixture.h"\n' + '\n'.join(
            offers[name] for name in ("Actor_OfferGetItem", "Actor_OfferGetItemNearby", "Actor_OfferCarry")) + '\n' +
            functions((ROOT / "soh/src/overlays/actors/ovl_En_Viewer/static_story_actor.c").read_text())["StaticStoryActor_GetType"])
        parameter = functions((ROOT / "soh/src/code/z_parameter.c").read_text())
        weapon_upgrades = ROOT / "soh/mods/items/logic/weapon_upgrades"
        great_fairy_flag = re.search(r"^#define WEAPON_UPGRADE_BGS_GREAT_FAIRY\b[^\n]*",
                                    weapon_upgrades.with_suffix(".h").read_text(), re.M)[0]
        great_fairy_query = functions(weapon_upgrades.with_suffix(".c").read_text())["WeaponUpgrade_HasGreatFairy"]
        (build / "parameter.c").write_text("\n".join((
            '#include "time_pedestal_fixture.h"', great_fairy_flag, great_fairy_query,
            parameter["Inventory_IsGreatFairySwordEquipped"], parameter["Rando_Inventory_SwapAgeEquipment"],
            parameter["Inventory_SwapAgeEquipment"])))
        hud_source = parameter["func_80083108"]
        hud_start = hud_source.index("if (interfaceCtx->restrictions.bButton == 0)")
        hud_zero = block_from(hud_source, hud_start)
        hud_one_start = hud_source.index("if (interfaceCtx->restrictions.bButton == 1)", hud_start)
        hud_one = block_from(hud_source, hud_one_start)
        (build / "hud.c").write_text('#include "time_pedestal_fixture.h"\n' +
            "void Fixture_HudRestore(PlayState* play) { InterfaceContext* interfaceCtx = &play->interfaceCtx; s16 sp28 = 0;\n" +
            hud_zero + " else " + hud_one + "\n}\n" + parameter["func_80084BF4"])
        player = functions(player_source)
        turn_list = re.search(r"static s8 sActionHandlerListTurnInPlace\[\] = \{.*?^};", player_source, re.M | re.S)[0]
        (build / "interaction.c").write_text('#include "time_pedestal_fixture.h"\n' + turn_list + '\n' +
            'static s32 sUpperBodyIsBusy;\n' +
            'static s32 (*sActionHandlerFuncs[8])(Player*, PlayState*) = {\n'
            '    [PLAYER_ACTION_HANDLER_7] = Fixture_TurnActionHandler };\n' +
            player['Player_TryActionHandlerList'] + '\n' +
            's32 Fixture_TryTurnInPlace(PlayState* play, Player* player) {\n'
            '    return Player_TryActionHandlerList(play, player, sActionHandlerListTurnInPlace, true);\n}\n')
        player_body = ('#include "time_pedestal_fixture.h"\n' +
            "static Vec3f D_80855198 = { -1.0f, 70.0f, 20.0f };\n" + player["func_808519EC"] + "\n" +
            re.search(r"static struct_808551A4 D_808551A4\[\] = \{.*?^};", player_source, re.M | re.S)[0] + "\n" +
            re.search(r"static AnimSfxEntry D_808551AC\[\] = \{.*?^};", player_source, re.M | re.S)[0] + "\n" +
            player["func_80851A50"])
        player_body += "\nstatic Vec3f D_808546F4 = { -1.0f, 69.0f, 20.0f };\n"
        move = player["Player_UpdateCommon"]
        move = block_from(move, move.index("        if (this->skelAnime.movementFlags & 8)"))
        player_body += "\n" + functions((ROOT / "soh/src/code/z_lib.c").read_text())["Math_ApproachF"]
        player_body += "\nvoid Fixture_PlayerAnimationMove(PlayState* play, Player* this) {\n" + move + "\n}\n"
        # A held fade still reaches the root-movement queue even without a fresh
        # Link animation sample. Consume the queued translation as the engine does.
        movement = functions((ROOT / "soh/src/code/z_skelanime.c").read_text(),
                             {"SkelAnime_UpdateTranslation", "AnimationContext_MoveActor", "LinkAnimation_Once"})
        # Run the real arrival clock, including the initial frame-zero hold.
        # The engine fixture supplies animation samples at the resource boundary.
        player_body += "static void LinkAnimation_AnimateFrame(PlayState* play, SkelAnime* skelAnime) {}\n"
        player_body += movement["LinkAnimation_Once"] + "\n"
        movement_types = (ROOT / "soh/include/z64animation.h").read_text()
        player_body += struct_typedef(movement_types, "AnimEntryMoveActor") + "\n"
        player_body += "typedef union { AnimEntryMoveActor move; } AnimationEntryData;\n"
        player_body += movement["SkelAnime_UpdateTranslation"] + "\n" + movement["AnimationContext_MoveActor"] + "\n"
        player_body += ("void Fixture_FlushPlayerMove(PlayState* play, Player* player, f32 scale) {\n"
                        "    AnimationEntryData data = { .move = { &player->actor, &player->skelAnime, scale } };\n"
                        "    AnimationContext_MoveActor(play, &data);\n}\n")
        for name in ("D_808549F0", "D_808549F4"):
            player_body += re.search(r"static AnimSfxEntry " + name + r"\[\] = \{.*?^};", player_source, re.M | re.S)[0] + "\n"
        for name in ("Player_StartMode_TimeTravel", "func_8083C0E8", "func_8084E988",
                     "Player_FinishTimePedestalArrival", "Player_Action_8084E9AC"):
            if name in player:
                player_body += player[name] + "\n"
        # Run the native idle entrance and its action countdown on dry ground.
        # Water, conveyors, item use, talk and door-camera effects are absent here.
        starting = player["Player_SetStartingMovement"]
        player_body += """
static f32 sWaterSpeedFactor = 1.0f;
static s16 sConveyorSpeed, sConveyorYaw;
static void func_80832440(PlayState* play, Player* player) {}
static void func_8005B1A4(Camera* camera) {}
static s32 func_80845C68(PlayState* play, s32 data) { return data; }
static s32 Player_ActionHandler_13(Player* player, PlayState* play) { return false; }
static s32 Player_ActionHandler_Talk(Player* player, PlayState* play) { return false; }
static void func_8083CF5C(Player* player, PlayState* play) { func_8083C0E8(player, play); }
"""
        player_body += player["func_80838E70"] + "\n"
        player_body += starting[:starting.index("{") + 1] + "\n" + starting[starting.index("    func_80838E70("):] + "\n"
        player_body += player["Player_StartMode_Idle"] + "\n" + player["Player_Action_80845CA4"] + "\n"
        init = player["Player_Init"]
        start = init.find("    if (BgTokiSwd_BeginTimePedestalArrival")
        if start < 0:
            start = init.index("    if (GameInteractor_Should(VB_EXECUTE_PLAYER_STARTMODE_FUNC")
        end = init.index("    if (startMode != PLAYER_START_MODE_NOTHING)", start)
        player_body += "static void (*sStartModeFuncs[16])(PlayState*, Player*) = {\n"
        player_body += "[PLAYER_START_MODE_IDLE] = Player_StartMode_Idle, [PLAYER_START_MODE_TIME_TRAVEL] = Player_StartMode_TimeTravel };\n"
        player_body += "void Fixture_PlayerStartMode(PlayState* play, s32 startMode) { Player* this = GET_PLAYER(play);\n" + init[start:end] + "}\n"
        (build / "player.c").write_text(player_body)
        render = functions((ROOT / "soh/src/code/z_player_lib.c").read_text())
        # Exercise the actual final override order, with incoming hand/model DLs
        # and the resource manager supplied at the graphics boundary.
        tail = render["Player_OverrideLimbDrawGameplayDefault"]
        tail = tail[tail.index("    GameInteractor_Should(VB_PLAYER_OVERRIDE_LIMB_DRAW"):]
        helpers = "static s32 sLeftHandType, sRightHandType;\nstatic s32 sDListsLodOffset;\n" + render["Player_ApplyBackEquipmentVisibility"] + "\n"
        helpers += "static struct { u8 r, g, b; } sPlayerBodyEnvColor;\n"
        if "Player_ReverseTimePedestalEquipmentSword" in render:
            helpers += render["Player_ReverseTimePedestalEquipmentSword"] + "\n"
        if "Player_ApplyTimePedestalSword" in render:
            helpers += render["Player_ApplyTimePedestalSword"] + "\n"
        post_hand = render["Player_PostLimbDrawGameplay"]
        post_sword = block_from(post_hand, post_hand.index("        if ((*dList != NULL)"))
        flex_limb = functions((ROOT / "soh/src/code/z_skelanime.c").read_text())["SkelAnime_DrawFlexLimbLod"]
        animation_header = (ROOT / "soh/include/z64animation.h").read_text()
        limb_done = re.search(r"^#define LIMB_DONE\s+\S+", animation_header, re.M)[0]
        # The insertion cue owns its sword in this fixture. Active Four and its
        # compound allocator are exercised by the dedicated visibility fixture.
        sword_boundary = '''
typedef struct GraphicsContext GraphicsContext;
static Gfx* Player_GetSeasonalAimingWeapon(PlayState* play, Player* player) { return NULL; }
static u8 FourSword_IsEquipped(void) { return 0; }
static u8 WeaponUpgrade_ApplyHeldSwordDL(Gfx** dList, void* hand, Player* player, u8 r, u8 g, u8 b) {
    abort();
}
static void* Graph_Alloc(GraphicsContext* gfxCtx, size_t size) {
    abort();
}
'''
        # Keep the production traversal and capture predicate, with no skinning
        # or graphics allocation needed for this single limb.
        flex_boundary = '''
typedef s32 (*OverrideLimbDrawOpa)(PlayState*, s32, Gfx**, Vec3f*, Vec3s*, void*);
typedef void (*PostLimbDrawOpa)(PlayState*, s32, Gfx**, Vec3s*, void*);
#define SEGMENTED_TO_VIRTUAL(pointer) (pointer)
#define MATRIX_TOMTX(matrix) ((void)(matrix))
#define PlayerFlexSkin_RecordDraw(...) ((void)0)
static void PlayerFlexSkin_ApplyArmPose(s32 limbIndex, Vec3s* rotation) {}
static void Matrix_TranslateRotateZYX(Vec3f* pos, Vec3s* rotation) {}
static Gfx* PlayerFlexSkin_SelectDraw(s32 index, Gfx* selected, Gfx* original, Gfx** rigid) {
    *rigid = selected;
    return selected;
}
static Gfx* sSelectedHand;
static s32 Fixture_OverrideHand(PlayState* play, s32 limb, Gfx** dList, Vec3f* pos, Vec3s* rot, void* actor) {
    *dList = sSelectedHand;
    return false;
}
'''
        flex_wrapper = '''
void Fixture_DrawHandLod(PlayState* play, Player* player, s32 limb, Gfx* original, Gfx* selected) {
    LodLimb hand = { .child = LIMB_DONE, .sibling = LIMB_DONE, .dLists = { original, original } };
    void* skeleton[PLAYER_LIMB_R_HAND] = { 0 };
    Vec3s joints[PLAYER_LIMB_R_HAND + 1] = { 0 };
    Mtx matrix[1];
    Mtx* cursor = matrix;
    Mtx** previous = play->flexLimbOverrideMTX;
    skeleton[limb - 1] = &hand;
    sSelectedHand = selected;
    sLeftHandType = player->leftHandType;
    SkelAnime_DrawFlexLimbLod(play, limb - 1, skeleton, joints, Fixture_OverrideHand,
                            Player_PostLimbDrawGameplay, player, 0, &cursor);
    play->flexLimbOverrideMTX = previous;
}
'''
        # Supply the final hand type at this boundary, initialized by the root
        # limb and potentially changed by a different weapon owner in gameplay.
        (build / "render.c").write_text('#include "time_pedestal_fixture.h"\n' + sword_boundary + helpers +
            "static s32 Fixture_RenderTail(PlayState* play, Player* this, s32 limbIndex, Gfx** dList, Vec3s* rot) {\n"
            # Supply the earlier limb-selection result. This fixture's fire
            # renderer boundary has no progressive resources and returns NULL.
            "void* thisx = this;\nu8 mayDrawProgressiveFire = limbIndex == PLAYER_LIMB_L_HAND;\n" + tail + "\n"
            "void Fixture_ApplyLateHandOverrides(PlayState* p, Player* player, s32 limb, Gfx** dl) {\n"
            "Vec3s rot = { 0 }; Fixture_RenderTail(p, player, limb, dl, &rot);\n}\n"
            "void Fixture_ApplyLateHandOverridesWithRot(PlayState* p, Player* player, s32 limb, Gfx** dl, Vec3s* rot) {\n"
            "Fixture_RenderTail(p, player, limb, dl, rot);\n}\n"
            "static void Player_PostLimbDrawGameplay(PlayState* play, s32 limbIndex, Gfx** dList, Vec3s* rot, void* thisx) {\n"
            "Player* this = thisx;\nif (limbIndex == PLAYER_LIMB_L_HAND) {\n" + post_sword + "\n}\n}\n" +
            render["Player_CaptureDrawnSwordAura"] + "\n" + limb_done + "\n" + struct_typedef(animation_header, "LodLimb") +
            "\n" + flex_boundary + flex_limb + "\n" + flex_wrapper)
        pak_source = (ROOT / "soh/mods/pak_loader/pak_loader.cpp").read_text().replace('extern "C" ', '')
        pak_names = ("PakLoader_IsRemoteRenderActive", "sBodySelectionEnabled", "GerudoOwnsLocalBody", "FindEquip",
                     "PakLoader_GetEquipDL", "PakLoader_UsedCombinedDL")
        pak = functions(pak_source, pak_names)
        (build / "pak.cpp").write_text('#include "time_pedestal_fixture.h"\n#include <cstring>\n' +
            "extern std::map<u32, Gfx*> fixturePakEquipment;\n"
            "extern const char* fixtureForcedForm;\n"
            "static const char* O2rLoader_GetForcedName() { return fixtureForcedForm; }\n"
            "static int sForcedModelIndex = -1, sSelectedEquipIndex = -1, sForcedEquipIndex = -1;\n"
            "static s32 sSeasonalModelIndex = -1;\n"
            "static bool sRemoteRenderActive = false;\n"
            "static u8 sPakLeftHandCombined, sPakRightHandCombined;\n"
            "static void EnsureSlotMixLoaded() {}\n"
            "static bool AnySlotMixActive() { return PakLoader_HasActiveModel(); }\n"
            "static std::map<u32, Gfx*>* sGetEquipDLs() { return &fixturePakEquipment; }\n"
            "static bool IsValidGfxPtrOrOtrPath(Gfx* p) { return (uintptr_t)p > 4096; }\n"
            "#define PAK_LOG(...) ((void)0)\n" + "\n".join(pak[name] for name in pak_names))
        custom = functions((ROOT / "soh/soh/Enhancements/customequipment.cpp").read_text().replace('extern "C" ', ''),
                           {"LoadGfxByName", "LoadCustomGfx", "CustomEquipment_GetTimePedestalSwordDL",
                            "CustomEquipment_OverrideMasterSwordHand"})
        (build / "custom.cpp").write_text('#include "time_pedestal_fixture.h"\n' +
            '#include "combo/render/sword_element_aura_identity.h"\n' +
            "static const char* ResolveCustomFPSHand(const char* path) { return path; }\n"
            "#define BuildHandItemDL Fixture_BuildHandItemDL\n"
            "#define BuildTimePedestalHandItemDL(p,d,h,s) Fixture_BuildHandItemDL(p,d,h,s,false)\n" +
            "\n".join(custom.values()))
        play_destroy = functions((ROOT / "soh/src/code/z_play.c").read_text())["Play_Destroy"]
        start = play_destroy.index("if (gSaveContext.linkAge != play->linkAgeOnLoad)")
        (build / "handoff.c").write_text('#include "time_pedestal_fixture.h"\n' +
            "void Fixture_PlayDestroyAgeHandoff(PlayState* play) { Player* player = GET_PLAYER(play);\n" +
            block_from(play_destroy, start) + "\n}\n")
        (build / "save.c").write_text('#include "time_pedestal_fixture.h"\n' +
            functions((ROOT / "soh/src/code/z_play.c").read_text())["Play_PerformSave"])
        sram = functions((ROOT / "soh/src/code/z_sram.c").read_text())["Sram_OpenSave"]
        repair_start = sram.index("if (LINK_AGE_IN_YEARS == YEARS_ADULT && !CHECK_OWNED_EQUIP")
        repair_end = sram.index("if (GameInteractor_Should(VB_REVERT_SPOILING_ITEMS", repair_start)
        (build / "reload.c").write_text('#include "time_pedestal_fixture.h"\n' +
            "void Fixture_AdultLoadRepair(void) {\n" + sram[repair_start:repair_end] + "\n}\n")
        give = parameter.get("ItemGrantAudit_ItemGive", parameter["Item_Give"])
        sword_start = give.index("if ((item >= ITEM_SWORD_KOKIRI) && (item <= ITEM_SWORD_BGS))")
        (build / "ownership.c").write_text('#include "time_pedestal_fixture.h"\n' +
            "u8 Fixture_GiveSword(PlayState* play, u8 item) {\n" + block_from(give, sword_start) +
            "\nreturn ITEM_NONE;\n}\n" +
            functions((ROOT / "soh/src/code/z_inventory.c").read_text())["Inventory_DeleteEquipment"])
        metadata = functions((ROOT / "soh/mods/nei_save.cpp").read_text())
        rito = functions((ROOT / "soh/mods/transformation_masks/custom_forms.cpp").read_text().replace('extern "C" ', ''))
        (build / "metadata.cpp").write_text('#include "time_pedestal_fixture.h"\n#include "combo/menu/ItemGrantAuditBridge.h"\n' +
            trade_reconciliation() +
            "\n".join('extern "C" ' + rito[name] for name in
                      ("RitoMask_IsOwned", "RitoItem_NoteCellItem", "RitoMask_MigrateLegacy")) + "\n" +
            "static NeiSaveData& gNeiSave = *Nei_Save();\n" + metadata["NeiSave_Save"] + "\n" + metadata["NeiSave_Load"])
        (build / "music.c").write_text('#include "time_pedestal_fixture.h"\n' +
            functions((ROOT / "soh/src/code/z_kankyo.c").read_text())["Environment_PlaySceneSequence"])
        ext_source = (ROOT / "soh/mods/extended_equipment.c").read_text()
        ext = functions(ext_source)
        ext_names = ["ExtEquip_GetAgeReq", "ExtEquip_CheckAgeReq", "ExtEquip_SetCurrentByType", "ExtEquip_GetBit",
                     "ExtEquip_HasItem", "ExtEquip_OwnedShieldBase", "ExtEquip_ApplyVanillaBase",
                     "ExtEquip_TridentAllowsShield", "ExtEquip_ApplyTridentShieldPolicy", "ExtEquip_SetSlot",
                     "ExtEquip_ValidateForAge", "ExtEquip_GetCurrent", "ExtEquip_GetItemId"]
        if "ExtEquip_ValidateForAgeWithoutProgression" in ext:
            ext_names.append("ExtEquip_ValidateForAgeWithoutProgression")
        ext_body = "\n".join(ext[name][:ext[name].index("{")] + ";" for name in ext_names)
        ext_body += "\n" + re.search(r"static const u8 sExtEquipAgeReqs\[4\]\[3\] = \{.*?^};", ext_source, re.M | re.S)[0]
        ext_body += "\n" + "\n".join(ext[name] for name in ext_names)
        (build / "extended.c").write_text('#include "time_pedestal_fixture.h"\n' + ext_body)
        (build / "switch.cpp").write_text('#include "time_pedestal_fixture.h"\n' +
            'extern "C" u8 WeaponUpgrade_HasGreatFairy(void);\n' +
            without_includes((ROOT / "soh/soh/Enhancements/SwitchAge.cpp").read_text()))
        buttons_source = (ROOT / "soh/mods/ext_buttons/ext_buttons.cpp").read_text()
        (build / "buttons.cpp").write_text('#include "time_pedestal_fixture.h"\n' +
            '#define EXT_BUTTON_ITEM(button) (gSaveContext.ship.extButtons.items[button])\n' +
            buttons_source[buttons_source.index('extern "C" {'):])
        # No MM transformation or sword hand-model registration is active in these cases.
        (build / "render_boundaries.cpp").write_text('#include "time_pedestal_fixture.h"\n'
            '#include "tests/fixtures/medallion_pose_inactive.h"\n'
            'extern "C" {\n'
            'Gfx *gPlayerLeftHandOpenDLs[4]{}, *sPlayerRightHandOpenDLs[4]{};\n'
            'void DinFireSword_CopyHandModel(Player*, void*, void*) {}\n'
            'u8 MmForm_IsNativeTransformationPlaying(PlayState*, Player*) { return false; }\n'
            '}\n')
        arrays = '#include "time_pedestal_fixture.h"\n#include "z64cutscene_commands.h"\n'
        for number in (1, 2, 3):
            arrays += without_includes((ACTOR / f"z_bg_toki_swd_cutscene_data_{number}.c").read_text())
        (build / "scripts.c").write_text(arrays)
        includes = ["-I" + str(p) for p in (ROOT, build, ROOT / "soh/tests", ROOT / "soh/include", ROOT / "soh", ACTOR)]
        sources = [build / name for name in
                   ("actor.c", "collision.c", "offers.c", "interaction.c", "parameter.c", "player.c", "render.c", "scripts.c", "handoff.c", "extended.c", "hud.c", "save.c", "music.c", "reload.c", "ownership.c")]
        helper = ACTOR / "time_pedestal_cutscene.c"
        if helper.exists():
            (build / "cutscene.c").write_text('#include "time_pedestal_fixture.h"\n' + without_includes(helper.read_text()))
            sources.append(build / "cutscene.c")
        objects = []
        for source_path in sources:
            obj = source_path.with_suffix(".o")
            subprocess.run(["cc", "-std=c11", "-g", "-Wno-missing-braces", "-Werror=implicit-function-declaration", *includes,
                            "-c", str(source_path), "-o", str(obj)], check=True)
            objects.append(str(obj))
        executable = build / "time_pedestal_test"
        subprocess.run(["c++", "-std=c++20", "-g", "-Wall", *includes, str(build / "switch.cpp"),
                        str(build / "buttons.cpp"),
                        str(build / "render_boundaries.cpp"),
                        str(build / "metadata.cpp"), str(build / "pak.cpp"), str(build / "custom.cpp"),
                        str(ROOT / "soh/tests/time_pedestal_test.cpp"), *objects, "-lm", "-o", str(executable)], check=True)
        subprocess.run([str(executable), *sys.argv[1:]], check=True)


if __name__ == "__main__":
    main()
