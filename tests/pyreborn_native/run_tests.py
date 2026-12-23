#!/usr/bin/env python3
"""Both native Pyreborn hosts: dispatch, lifecycle/input, scoped rendering & AT-only filtering.

These source wiring checks do not substitute for native compilation or gameplay.
"""
from pathlib import Path
import json
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]


def body(source, signature):
    start = source.index("{", source.index(signature))
    depth = 0
    for p in range(start, len(source)):
        if source[p] == "{":
            depth += 1
        elif source[p] == "}":
            depth -= 1
            if depth == 0:
                return source[start:p+1]
    raise AssertionError(f"Unclosed function: {signature}")


def ordered(source, *tokens):
    indices = [source.index(t) for t in tokens]
    assert indices == sorted(indices), tokens


for host in ("soh", "mm"):
    player = (ROOT / host / "src/overlays/actors/ovl_player_actor/z_player.c").read_text()
    lib = (ROOT / host / "src/code/z_player_lib.c").read_text()
    col = (ROOT / host / "src/code/z_collision_check.c").read_text()
    menu = (ROOT / ("soh/soh/SohGui/SohMenuNEI.cpp" if host == "soh" else "mm/2s2h/BenGui/BenMenu.cpp")).read_text()
    pause = (ROOT / ("soh/soh/Enhancements/custom-message/PauseItemDescriptions.cpp" if host == "soh"
                     else "mm/2s2h/CustomMessage/PauseItemDescriptions.cpp")).read_text()
    use = body(player, "void Player_UseItem(PlayState* play, Player* this, " +
               ("s32 item) {" if host == "soh" else "ItemId item) {"))
    use = " ".join(use.split())
    # Dispatch returns only when claimed: other forms and original item path remain.
    ordered(use, "if (PyrebornUseItem(play, this, item)) return;",
            "if (NightstalkerUseItem", "if (ZephyrUseItem", "if (SoulweaverUseItem",
            "if (LuminaryUseItem", "if (HydroUseItem")
    init = body(player, "void Player_Init(Actor* thisx, " +
                ("PlayState* play2) {" if host == "soh" else "PlayState* play) {"))
    destroy = body(player, "void Player_Destroy(Actor* thisx, PlayState* play) {")
    for lifecycle in (init, destroy):
        assert lifecycle.count("PyrebornReset((Player*)thisx);") == 1
        ordered(lifecycle, "PyrebornReset((Player*)thisx);", "NightstalkerReset((Player*)thisx);",
                "ZephyrReset((Player*)thisx);", "SoulweaverReset((Player*)thisx);",
                "LuminaryReset((Player*)thisx);", "HydroReset((Player*)thisx);")
    update = body(player, "void Player_Update(Actor* thisx, PlayState* play) {")
    ordered(update, "HydroBeginInput(play, this);", "LuminaryBeginInput(play, this);",
            "SoulweaverBeginInput(play, this);", "ZephyrBeginInput(play, this);",
            "NightstalkerBeginInput(play, this);", "PyrebornBeginInput(play, this);",
            "Player_BanjoBeginInput(play, this);", "Player_BanjoEndInput(play, this);",
            "PyrebornEndInput(play, this);", "NightstalkerEndInput(play, this);",
            "ZephyrEndInput(play, this);", "SoulweaverEndInput(play, this);",
            "LuminaryEndInput(play, this);", "HydroEndInput(play, this);")
    assert update.count("PyrebornBeginInput(play, this);") == update.count("PyrebornEndInput(play, this);") == 1

    # Reuse native movement/collision; no movement path, gravity exemption
    # or OC collision bypass specific to Pyreborn.
    inc = '#include "combo/gameplay/pyreborn/PyrebornPlayer.inc"'
    assert player.count(inc) == 1
    ordered(player, '#include "combo/gameplay/nightstalker/NightstalkerPlayer.inc"', inc)
    if host == "mm":
        ordered(player, "#define HYDRO_HOST_MM", inc, "#undef HYDRO_HOST_MM")
    move = body(player, "void Player_UpdateCommon(Player* this, PlayState* play, Input* input) {" if host == "soh"
                else "void func_80844784(PlayState* play, Player* this) {")
    integrator = "Actor_UpdateVelocityXZGravity" if host == "soh" else "Actor_UpdateVelocityWithGravity"
    ordered(move, "ZephyrBeforeMove(play, this);", "NightstalkerBeforeMove(play, this);",
            "PyrebornBeforeMove(play, this);", f"Player_BanjoMoveWithGravity(play, this, {integrator});",
            "ZephyrAfterMove(this, zephyrOldGravity);", "Actor_UpdatePos(&this->actor);")
    assert player.count("PyrebornBeforeMove(play, this);") == 1
    if host == "soh":
        ordered(move[move.index("ZephyrAfterMove(this, zephyrOldGravity);"):],
                "Actor_UpdatePos(&this->actor);", "Player_ProcessSceneCollision(play, this);")
    else:
        common = body(player, "void Player_UpdateCommon(Player* this, PlayState* play, Input* input) {")
        assert "func_80844784(play, this);" in common
        assert "PyrebornBeforeMove" not in common

    ac = body(col, f"void CollisionCheck_AC({'PlayState*' if host == 'soh' else 'struct PlayState*'} play,")
    at_name, ac_name = ("colAT", "colAC") if host == "soh" else ("atCol", "acCol")
    ac_test = f"if (!Pyreborn_CollisionTargetAllowed(play, {at_name}, {ac_name}->actor)) {{"
    ordered(ac, "AC_ON", f"{ac_name}->actor->update == NULL", "AC_TYPE_ALL", "AT_SELF",
            f"if (!Zephyr_CollisionTargetAllowed(play, {at_name}, {ac_name}->actor)) {{",
            f"if (!Nightstalker_CollisionTargetAllowed(play, {at_name}, {ac_name}->actor)) {{",
            ac_test, f"sACVsFuncs[{at_name}->shape][{ac_name}->shape](play, colChkCtx, {at_name}, {ac_name});")
    assert "continue;" in body(ac, ac_test)
    if host == "soh":
        ordered(ac, "Randomizer_SoulCanDamageActor", ac_test, "sACVsFuncs")
    assert col.count("Pyreborn_CollisionTargetAllowed(") == 2
    oc = body(col, f"void CollisionCheck_OC({'PlayState*' if host == 'soh' else 'struct PlayState*'} play,")
    assert "Pyreborn" not in oc

    # The fire material is exclusive and never installed on other players,
    # echoes, non-default body passes, or the UI.
    draw = body(player, "void Player_DrawGameplay(PlayState* play, Player* this,")
    # Match the same predicates regardless of clang-format line wrapping.
    draw = " ".join(draw.split())
    assert "this == GET_PLAYER(play) && this->actor.scale.y > 0.0f" in draw
    assert "overrideLimbDraw == Player_OverrideLimbDrawGameplayDefault" in draw
    assert "pyrebornActive = localBody && PyrebornActive(this)" in draw
    assert "pyrebornBody = pyrebornActive && PyrebornBodyReady(this)" in draw
    for other in ("nightstalkerActive", "zephyrActive", "soulweaverActive", "luminaryActive", "waterPreview", "shadowPlayer"):
        assert f"{other} = !pyrebornActive && " in draw
    ordered(draw, "if (pyrebornBody) {", "PyrebornMaterial_Push(POLY_OPA_DISP, POLY_XLU_DISP);",
            "NightstalkerMaterial_Push", "ZephyrMaterial_Push", "SoulweaverMaterial_Push", "LuminaryMaterial_Push",
            "HydromancerPreview_Push", "ShadowPlayer_Push", "Player_DrawImpl(",
            "PyrebornMaterial_Pop(POLY_OPA_DISP, POLY_XLU_DISP);", "NightstalkerMaterial_Pop",
            "ZephyrMaterial_Pop", "SoulweaverMaterial_Pop", "LuminaryMaterial_Pop", "HydromancerPreview_Pop",
            "ShadowPlayer_Pop", "PyrebornDraw(play, this, localBody);", "ShadowPlayer_DrawShimmer")
    assert draw.count("if (pyrebornBody) {") == 2
    assert player.count("PyrebornMaterial_Push(") == player.count("PyrebornMaterial_Pop(") == 1
    override = body(lib, "s32 Player_OverrideLimbDrawGameplayDefault(")
    p = "this" if host == "soh" else "player"
    ordered(override, "Player_OverrideLimbDrawGameplayCommon", f"if ({p} == GET_PLAYER(play))",
            f"Zephyr_PoseLimb({p}, limbIndex, rot);", f"Nightstalker_PoseLimb({p}, limbIndex, rot);",
            f"Pyreborn_PoseLimb({p}, limbIndex, rot);", "return false;")
    assert lib.count(f"Pyreborn_PoseLimb({p}, limbIndex, rot);") == 1
    assert menu.count('"gEnhancements.SkijerNEI.AlternativeSW97Spells"') == 1
    for text in ("Fire Medallion", "Pyreborn", "B tap: Flame Lash", "B hold/release: Eruption",
                 "R tap: Cinderwake", "R hold/release: Firewall", "Pyreborn is third-person only;",
                 "OFF restores original SW97"):
        assert text in menu
    assert "Fire spell, 12 MP." in pause
    text_token = "*textId == TEXT_DESC_MEDALLION_FIRE" if host == "soh" else "itemId == ITEM_MEDALLION_FIRE"
    ordered(pause[pause.index(text_token):], text_token, "SW97_MEDALLIONS_ENABLED()",
            'CVarGetInteger("gEnhancements.SkijerNEI.AlternativeSW97Spells", 0)',
            "Pyreborn form, 4 MP to enter.")
    print(f"PASS {host}: Pyreborn opt-in dispatch, input/lifecycle, native mover, AT-only filtering, "
          "six exclusive materials/local pose, legacy Fire description preserved")

# Reciprocal cleanup before paying entry cost in each existing form.
for form, prefix, cost in (("hydromancer", "Hydro", "HYDRO_ENTRY_COST"), ("luminary", "Luminary", "LUMINARY_ENTRY_COST"),
                          ("soulweaver", "Soulweaver", "SOUL_ENTRY_COST"), ("zephyr", "Zephyr", "ZEPHYR_ENTRY_COST"),
                          ("nightstalker", "Nightstalker", "NIGHTSTALKER_ENTRY_COST")):
    fn = "HydromancerPlayer.inc" if form == "hydromancer" else f"{prefix}Player.inc"
    source = (ROOT / "combo/gameplay" / form / fn).read_text()
    use = body(source, f"static int {prefix}UseItem(")
    ordered(use, "ItemMagic_HasEnough(", "PyrebornReset(p);", "ItemMagic_Consume(")
    assert use.count("PyrebornReset(p);") == 1 and cost in use
manifest = json.loads((ROOT / "scripts/ci/regressions.json").read_text())
for test in ("pyreborn_gameplay", "pyreborn_native", "pyreborn_shader"):
    assert json.dumps(manifest).count(f"tests/{test}/run_tests.py") == 1
print("PASS: reciprocal form cleanup and three Pyreborn suites registered alongside existing forms")

# Exercise the shared fire/wind/shadow audio phase selectors with actual native
# identifier tables and deterministic recording sinks (not mixer playback).
subprocess.run([sys.executable, "-B", str(Path(__file__).with_name("test_form_audio.py"))], check=True)
