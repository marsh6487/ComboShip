#!/usr/bin/env python3
"""Native Zephyr wiring in both hosts (not a substitute for runtime gameplay tests)."""

from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[2]


def body(source, signature):
    offset = source.index(signature)
    start = source.index("{", offset)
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
    positions = [source.index(token) for token in tokens]
    assert positions == sorted(positions), tokens


for host in ("soh", "mm"):
    native = (ROOT / host / "src/overlays/actors/ovl_player_actor/z_player.c").read_text()
    lib = (ROOT / host / "src/code/z_player_lib.c").read_text()
    col = (ROOT / host / "src/code/z_collision_check.c").read_text()
    menu = (ROOT / ("soh/soh/SohGui/SohMenuNEI.cpp" if host == "soh" else "mm/2s2h/BenGui/BenMenu.cpp")).read_text()
    pause = (ROOT / ("soh/soh/Enhancements/custom-message/PauseItemDescriptions.cpp" if host == "soh"
                     else "mm/2s2h/CustomMessage/PauseItemDescriptions.cpp")).read_text()
    use = body(native, "void Player_UseItem(PlayState* play, Player* this, " +
               ("s32 item) {" if host == "soh" else "ItemId item) {"))
    use = " ".join(use.split())
    ordered(use, "if (ZephyrUseItem", "if (SoulweaverUseItem", "if (LuminaryUseItem", "if (HydroUseItem")
    assert "if (ZephyrUseItem(play, this, item)) return;" in use

    init = body(native, "void Player_Init(Actor* thisx, " +
                ("PlayState* play2) {" if host == "soh" else "PlayState* play) {"))
    destroy = body(native, "void Player_Destroy(Actor* thisx, PlayState* play) {")
    for lifecycle in (init, destroy):
        ordered(lifecycle, "ZephyrReset((Player*)thisx);", "SoulweaverReset((Player*)thisx);")

    update = body(native, "void Player_Update(Actor* thisx, PlayState* play) {")
    ordered(update, "HydroBeginInput(play, this);", "LuminaryBeginInput(play, this);",
            "SoulweaverBeginInput(play, this);", "ZephyrBeginInput(play, this);",
            "Player_BanjoBeginInput(play, this);", "Player_BanjoEndInput(play, this);",
            "ZephyrEndInput(play, this);", "SoulweaverEndInput(play, this);",
            "LuminaryEndInput(play, this);", "HydroEndInput(play, this);")

    can_launch = body(native, "static int ZephyrNativeCanLaunch(PlayState* play, Player* p) {")
    for needed in ("Player_BanjoCanTakeOff", "Player_BanjoHasGameplayInput", "Player_BanjoIsLocomotion",
                   "!Player_BanjoHasContextAction", "!Player_InCsMode", "PLAYER_CSACTION_NONE",
                   "p->meleeWeaponState == 0", "BGCHECKFLAG_WATER", "movementFlags"):
        assert needed in can_launch
    assert ("sFloorType != 7" if host == "soh" else "sPlayerFloorType != FLOOR_TYPE_7") in can_launch
    aerial = body(native, "static int ZephyrNativeIsAerial(Player* p) {")
    assert "Player_BanjoIsAerial(p)" in aerial and "BGCHECKFLAG_GROUND | BGCHECKFLAG_WATER" in aerial
    launch = body(native, "static int ZephyrNativeLaunch(PlayState* play, Player* p, f32 velocity) {")
    transition = ("Player_SetupGroundJump(p, &gPlayerAnim_link_normal_jump, velocity, play);" if host == "soh"
                  else "func_80834D50(play, p, &gPlayerAnim_link_normal_jump, velocity, NA_SE_NONE);")
    ordered(launch, "if (!ZephyrNativeCanLaunch(play, p))", "return 0;", transition,
            "if (p->actor.velocity.y > velocity)", "p->actor.velocity.y = velocity;",
            "p->fallStartHeight =", "p->actor.bgCheckFlags &= ~BGCHECKFLAG_GROUND_TOUCH;",
            "p->fallDistance = 0;", "return ZephyrNativeIsAerial(p);")
    assert not re.search(r"actor\.world\.pos\.[xyz]\s*=", launch)
    ordered(native, '#include "combo/gameplay/soulweaver/SoulweaverPlayer.inc"',
            "static int ZephyrNativeCanLaunch", "static int ZephyrNativeLaunch",
            '#include "combo/gameplay/zephyr/ZephyrPlayer.inc"')
    assert native.count('#include "combo/gameplay/zephyr/ZephyrPlayer.inc"') == 1

    # The velocity and gravity override is confined to the regular host
    # movement path; native position and background collision still execute.
    move = body(native, "void Player_UpdateCommon(Player* this, PlayState* play, Input* input) {" if host == "soh"
                else "void func_80844784(PlayState* play, Player* this) {")
    integrator = "Actor_UpdateVelocityXZGravity" if host == "soh" else "Actor_UpdateVelocityWithGravity"
    ordered(move, "const f32 zephyrOldGravity = ZephyrBeforeMove(play, this);",
            f"Player_BanjoMoveWithGravity(play, this, {integrator});",
            "ZephyrAfterMove(this, zephyrOldGravity);", "Actor_UpdatePos(&this->actor);")
    assert move.count("ZephyrBeforeMove(play, this)") == move.count("ZephyrAfterMove(this, zephyrOldGravity)") == 1
    if host == "soh":
        ordered(move[move.index("ZephyrAfterMove(this, zephyrOldGravity);"):],
                "Actor_UpdatePos(&this->actor);", "Player_ProcessSceneCollision(play, this);")
    else:
        common = body(native, "void Player_UpdateCommon(Player* this, PlayState* play, Input* input) {")
        assert "func_80844784(play, this);" in common
        assert "RocBoots_MoveWithGravity(this, Actor_MoveWithGravity)" in common
        assert "ZephyrBeforeMove" not in common
    assert native.count("ZephyrBeforeMove(play, this)") == 1

    # The narrow filter is applied only to colliders which otherwise meet the
    # native AT/AC eligibility requirements; preserve other damage rules.
    ac = body(col, f"void CollisionCheck_AC({'PlayState*' if host == 'soh' else 'struct PlayState*'} play,")
    at_name, ac_name = ("colAT", "colAC") if host == "soh" else ("atCol", "acCol")
    ordered(ac, "AC_ON", "AC_TYPE_ALL", "AT_SELF",
            f"if (!Zephyr_CollisionTargetAllowed(play, {at_name}, {ac_name}->actor)) {{",
            f"sACVsFuncs[{at_name}->shape][{ac_name}->shape](play, colChkCtx, {at_name}, {ac_name});")
    assert "continue;" in body(ac, "if (!Zephyr_CollisionTargetAllowed")
    if host == "soh":
        ordered(ac, "Randomizer_SoulCanDamageActor", "Zephyr_CollisionTargetAllowed", "sACVsFuncs")
    assert col.count("Zephyr_CollisionTargetAllowed(") == 2  # declaration and dispatch only

    draw = body(native, "void Player_DrawGameplay(PlayState* play, Player* this,")
    # Match the same predicates regardless of clang-format line wrapping.
    draw = " ".join(draw.split())
    assert "zephyrActive = !pyrebornActive && !nightstalkerActive && localBody && ZephyrActive(this)" in draw
    assert "zephyrBody = zephyrActive && ZephyrBodyReady(this)" in draw
    for existing in ("soulweaverActive", "luminaryActive", "waterPreview", "shadowPlayer"):
        assert f"{existing} = !pyrebornActive && !nightstalkerActive && !zephyrActive && " in draw
    ordered(draw, "if (zephyrBody) {", "ZephyrMaterial_Push(POLY_OPA_DISP, POLY_XLU_DISP);",
            "SoulweaverMaterial_Push", "Player_DrawImpl(",
            "ZephyrMaterial_Pop(POLY_OPA_DISP, POLY_XLU_DISP);", "SoulweaverMaterial_Pop",
            "ZephyrDraw(play, this, localBody);")
    assert draw.count("ZephyrMaterial_Push(") == draw.count("ZephyrMaterial_Pop(") == 1
    assert draw.count("if (zephyrBody) {") == 2
    override = body(lib, "s32 Player_OverrideLimbDrawGameplayDefault(")
    p = "this" if host == "soh" else "player"
    ordered(override, "Player_OverrideLimbDrawGameplayCommon", f"if ({p} == GET_PLAYER(play))",
            f"Zephyr_PoseLimb({p}, limbIndex, rot);", "return false;")
    assert lib.count(f"Zephyr_PoseLimb({p}, limbIndex, rot);") == 1

    assert menu.count('"gEnhancements.SkijerNEI.AlternativeSW97Spells"') == 1
    for text in ("Forest Medallion", "Zephyr", "Windvault", "air dash", "A hold: glide", "OFF restores original SW97"):
        assert text in menu
    assert "SW97_MEDALLIONS_ENABLED()" in pause
    assert 'CVarGetInteger("gEnhancements.SkijerNEI.AlternativeSW97Spells", 0)' in pause
    assert "Zephyr form, 4 MP to enter." in pause
    assert "Wind spell, 12 MP." in pause  # original description remains available
    print(f"PASS {host}: forest dispatch, lifecycle, inputs, native jump/movement and filtered AC; "
          "exclusive material/pose and opt-in description")
