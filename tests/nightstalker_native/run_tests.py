#!/usr/bin/env python3
"""Cross-host Nightstalker hooks, native motion/collision and scoped renderer checks.

Static integration checks only; they do not substitute for native compilation,
visual review or gameplay in either host.
"""
from pathlib import Path
import json
import re

ROOT = Path(__file__).resolve().parents[2]


def body(source, signature):
    start = source.index("{", source.index(signature))
    depth = 0
    for pos in range(start, len(source)):
        if source[pos] == "{":
            depth += 1
        elif source[pos] == "}":
            depth -= 1
            if depth == 0:
                return source[start:pos + 1]
    raise AssertionError(f"Unclosed function: {signature}")


def ordered(source, *tokens):
    indices = [source.index(t) for t in tokens]
    assert indices == sorted(indices), tokens


for host in ("soh", "mm"):
    player = (ROOT / host / "src/overlays/actors/ovl_player_actor/z_player.c").read_text()
    lib = (ROOT / host / "src/code/z_player_lib.c").read_text()
    col = (ROOT / host / "src/code/z_collision_check.c").read_text()
    menu = (ROOT / ("soh/soh/SohGui/SohMenuNEI.cpp" if host == "soh" else "mm/2s2h/BenGui/BenMenu.cpp")).read_text()
    # Adjacent C++ string literals concatenate when compiled.
    menu = re.sub(r'"\s*\n\s*"', "", menu)
    pause = (ROOT / ("soh/soh/Enhancements/custom-message/PauseItemDescriptions.cpp" if host == "soh"
                     else "mm/2s2h/CustomMessage/PauseItemDescriptions.cpp")).read_text()

    use = body(player, "void Player_UseItem(PlayState* play, Player* this, " +
               ("s32 item) {" if host == "soh" else "ItemId item) {"))
    use = " ".join(use.split())
    ordered(use, "if (NightstalkerUseItem(play, this, item)) return;", "if (ZephyrUseItem",
            "if (SoulweaverUseItem", "if (LuminaryUseItem", "if (HydroUseItem")
    # Legacy use/dispatch stays below the early returns.
    init = body(player, "void Player_Init(Actor* thisx, " +
                ("PlayState* play2) {" if host == "soh" else "PlayState* play) {"))
    destroy = body(player, "void Player_Destroy(Actor* thisx, PlayState* play) {")
    for lifecycle in (init, destroy):
        ordered(lifecycle, "NightstalkerReset((Player*)thisx);", "ZephyrReset((Player*)thisx);",
                "SoulweaverReset((Player*)thisx);", "LuminaryReset((Player*)thisx);",
                "HydroReset((Player*)thisx);")
    update = body(player, "void Player_Update(Actor* thisx, PlayState* play) {")
    ordered(update, "HydroBeginInput(play, this);", "LuminaryBeginInput(play, this);",
            "SoulweaverBeginInput(play, this);", "ZephyrBeginInput(play, this);",
            "NightstalkerBeginInput(play, this);", "Player_BanjoBeginInput(play, this);",
            "Player_BanjoEndInput(play, this);", "NightstalkerEndInput(play, this);",
            "ZephyrEndInput(play, this);", "SoulweaverEndInput(play, this);",
            "LuminaryEndInput(play, this);", "HydroEndInput(play, this);")

    # Native helper deliberately reuses dry, grounded locomotion checks.
    can_act = body(player, "static int NightstalkerNativeCanAct(PlayState* play, Player* p) {")
    assert "return ZephyrNativeCanLaunch(play, p);" in can_act
    can_launch = body(player, "static int ZephyrNativeCanLaunch(PlayState* play, Player* p) {")
    for guard in ("Player_BanjoCanTakeOff", "Player_BanjoHasGameplayInput", "Player_BanjoIsLocomotion",
                  "!Player_BanjoHasContextAction", "!Player_InCsMode", "PLAYER_CSACTION_NONE",
                  "p->meleeWeaponState == 0", "BGCHECKFLAG_WATER", "movementFlags"):
        assert guard in can_launch
    target = body(player, "static Actor* NightstalkerNativeTarget(Player* p) {")
    assert "return p->focusActor;" in target
    ordered(player, '#include "combo/gameplay/zephyr/ZephyrPlayer.inc"', "static int NightstalkerNativeCanAct",
            "static Actor* NightstalkerNativeTarget", '#include "combo/gameplay/nightstalker/NightstalkerPlayer.inc"')
    inc = '#include "combo/gameplay/nightstalker/NightstalkerPlayer.inc"'
    assert player.count(inc) == 1
    if host == "mm":
        ordered(player, "#define HYDRO_HOST_MM", inc, "#undef HYDRO_HOST_MM")
    # Shadowstep changes motion through native integration, not Actor_UpdatePos bypass.
    move = body(player, "void Player_UpdateCommon(Player* this, PlayState* play, Input* input) {" if host == "soh"
                else "void func_80844784(PlayState* play, Player* this) {")
    integrator = "Actor_UpdateVelocityXZGravity" if host == "soh" else "Actor_UpdateVelocityWithGravity"
    ordered(move, "ZephyrBeforeMove(play, this);", "NightstalkerBeforeMove(play, this);",
            f"Player_BanjoMoveWithGravity(play, this, {integrator});",
            "ZephyrAfterMove(this, zephyrOldGravity);", "Actor_UpdatePos(&this->actor);")
    assert player.count("NightstalkerBeforeMove(play, this);") == 1
    if host == "soh":
        ordered(move[move.index("ZephyrAfterMove(this, zephyrOldGravity);"):],
                "Actor_UpdatePos(&this->actor);", "Player_ProcessSceneCollision(play, this);")
    else:
        common = body(player, "void Player_UpdateCommon(Player* this, PlayState* play, Input* input) {")
        assert "func_80844784(play, this);" in common
        assert "NightstalkerBeforeMove" not in common

    # AC stays after the native live/type/self gates and the Zephyr filter;
    # OoT's enemy-soul gate must remain intact. OC is scoped solely to object
    # pairs after native compatibility checks; geometry tests are untouched.
    ac = body(col, f"void CollisionCheck_AC({'PlayState*' if host == 'soh' else 'struct PlayState*'} play,")
    at_name, ac_name = ("colAT", "colAC") if host == "soh" else ("atCol", "acCol")
    ac_test = f"if (!Nightstalker_CollisionTargetAllowed(play, {at_name}, {ac_name}->actor)) {{"
    ordered(ac, "AC_ON", f"{ac_name}->actor->update == NULL", "AC_TYPE_ALL", "AT_SELF",
            f"if (!Zephyr_CollisionTargetAllowed(play, {at_name}, {ac_name}->actor)) {{", ac_test,
            f"sACVsFuncs[{at_name}->shape][{ac_name}->shape](play, colChkCtx, {at_name}, {ac_name});")
    assert "continue;" in body(ac, ac_test)
    if host == "soh":
        ordered(ac, "Randomizer_SoulCanDamageActor", ac_test, "sACVsFuncs")
    oc = body(col, f"void CollisionCheck_OC({'PlayState*' if host == 'soh' else 'struct PlayState*'} play,")
    left, right = ("left", "right") if host == "soh" else ("leftColP", "rightColP")
    oc_test = f"if (!Nightstalker_CollisionOverlapAllowed(play, (*{left})->actor, (*{right})->actor)) {{"
    ordered(oc, f"CollisionCheck_SkipOC(*{left})", f"CollisionCheck_SkipOC(*{right})",
            f"CollisionCheck_Incompatible(*{left}, *{right})", oc_test, "sOCVsFuncs",
            f"vsFunc(play, colChkCtx, *{left}, *{right});")
    assert "continue;" in body(oc, oc_test)
    for name in ("Nightstalker_CollisionTargetAllowed(", "Nightstalker_CollisionOverlapAllowed("):
        assert col.count(name) == 2  # declaration and its one applicable dispatch only

    draw = body(player, "void Player_DrawGameplay(PlayState* play, Player* this,")
    # Match the same predicates regardless of clang-format line wrapping.
    draw = " ".join(draw.split())
    assert "this == GET_PLAYER(play) && this->actor.scale.y > 0.0f" in draw
    assert "overrideLimbDraw == Player_OverrideLimbDrawGameplayDefault" in draw
    assert "nightstalkerActive = !pyrebornActive && localBody && NightstalkerActive(this)" in draw
    assert "nightstalkerBody = nightstalkerActive && NightstalkerBodyReady(this)" in draw
    assert "zephyrActive = !pyrebornActive && !nightstalkerActive && localBody" in draw
    for other in ("soulweaverActive", "luminaryActive", "waterPreview", "shadowPlayer"):
        assert f"{other} = !pyrebornActive && !nightstalkerActive && !zephyrActive && " in draw
    assert "ShadowPlayer_GetLegacyEnabled()" in draw
    ordered(draw, "if (nightstalkerBody) {",
            "NightstalkerMaterial_Push(POLY_OPA_DISP, POLY_XLU_DISP, NightstalkerMaterialPhase(this));",
            "ZephyrMaterial_Push", "SoulweaverMaterial_Push", "LuminaryMaterial_Push",
            "HydromancerPreview_Push", "ShadowPlayer_Push", "Player_DrawImpl(",
            "NightstalkerMaterial_Pop(POLY_OPA_DISP, POLY_XLU_DISP);", "ZephyrMaterial_Pop",
            "SoulweaverMaterial_Pop", "LuminaryMaterial_Pop", "HydromancerPreview_Pop",
            "ShadowPlayer_Pop", "NightstalkerDraw(play, this, localBody);", "ShadowPlayer_DrawShimmer")
    assert draw.count("if (nightstalkerBody) {") == 2
    assert draw.count("NightstalkerMaterial_Push(") == draw.count("NightstalkerMaterial_Pop(") == 1
    # Pose only the native third-person local body, after regular limb edits;
    # no leaked pose into first-person, echoes, or NPC bodies.
    override = body(lib, "s32 Player_OverrideLimbDrawGameplayDefault(")
    p = "this" if host == "soh" else "player"
    ordered(override, "Player_OverrideLimbDrawGameplayCommon", f"if ({p} == GET_PLAYER(play))",
            f"Zephyr_PoseLimb({p}, limbIndex, rot);", f"Nightstalker_PoseLimb({p}, limbIndex, rot);", "return false;")
    assert lib.count(f"Nightstalker_PoseLimb({p}, limbIndex, rot);") == 1
    assert menu.count('"gEnhancements.SkijerNEI.AlternativeSW97Spells"') == 1
    for text in ("Shadow Medallion", "Nightstalker", "Shadow Claw", "Umbral Rupture", "Shadowstep",
                 "Veil", "Z+R: Ambush", "Nightstalker is third-person only.", "OFF restores original SW97"):
        assert text in menu
    assert "Nightstalker form, 4 MP to enter." in pause
    assert "Dark spell, 12 MP." in pause
    text_token = "*textId == TEXT_DESC_MEDALLION_SHADOW" if host == "soh" else "itemId == ITEM_MEDALLION_SHADOW"
    ordered(pause[pause.index(text_token):], text_token, "SW97_MEDALLIONS_ENABLED()", 'CVarGetInteger("gEnhancements.SkijerNEI.AlternativeSW97Spells", 0)',
            "Nightstalker form, 4 MP to enter.")
    print(f"PASS {host}: Nightstalker opt-in dispatch, input/lifecycle, native Shadowstep movement, bounded AC/OC, "
          "exclusive materials/local pose, legacy Shadow description preserved")

manifest = json.loads((ROOT / "scripts/ci/regressions.json").read_text())
manifest_text = json.dumps(manifest)
for test in ("nightstalker_gameplay", "nightstalker_native", "nightstalker_shader"):
    assert manifest_text.count(f"tests/{test}/run_tests.py") == 1
print("PASS: three Nightstalker suites registered alongside existing alternate forms")
