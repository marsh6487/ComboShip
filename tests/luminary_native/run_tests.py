#!/usr/bin/env python3
"""Check native hook and echo contracts in both host sources.

This is static integration coverage; native syntax, graphics tests, and actual gameplay
are separately required. In particular it is not a rendered echo test.
"""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[2]


def body(source, signature):
    start = source.index(signature)
    start = source.index("{", start)
    depth = 0
    for pos in range(start, len(source)):
        if source[pos] == "{":
            depth += 1
        elif source[pos] == "}":
            depth -= 1
            if depth == 0:
                return source[start:pos + 1]
    raise AssertionError(f"Unclosed function: {signature}")


for host in ("soh", "mm"):
    native = (root / host / "src/overlays/actors/ovl_player_actor/z_player.c").read_text()
    lib = (root / host / "src/code/z_player_lib.c").read_text()
    menu = (root / ("soh/soh/SohGui/SohMenuNEI.cpp" if host == "soh" else "mm/2s2h/BenGui/BenMenu.cpp")).read_text()
    # Adjacent C++ string literals concatenate when compiled.
    menu = re.sub(r'"\s*\n\s*"', "", menu)
    # Medallion dispatch and lifecycle cleanup apply to both hosts (also original builds).
    use = body(native, "void Player_UseItem(PlayState* play, Player* this, " +
               ("s32 item) {" if host == "soh" else "ItemId item) {"))
    assert use.index("if (LuminaryUseItem") < use.index("if (HydroUseItem")
    init = body(native, "void Player_Init(Actor* thisx, " +
                ("PlayState* play2) {" if host == "soh" else "PlayState* play) {"))
    destroy = body(native, "void Player_Destroy(Actor* thisx, PlayState* play) {")
    for f in (init, destroy):
        assert "LuminaryReset((Player*)thisx);" in f
    update = body(native, "void Player_Update(Actor* thisx, PlayState* play) {")
    assert update.index("HydroBeginInput(play, this);") < update.index("LuminaryBeginInput(play, this);") < update.index("Player_BanjoBeginInput(play, this);")
    assert update.index("Player_BanjoEndInput(play, this);") < update.index("LuminaryEndInput(play, this);") < update.index("HydroEndInput(play, this);")
    assert re.search(r'#include "combo/gameplay/hydromancer/HydromancerPlayer.inc"\s*#include "combo/gameplay/luminary/LuminaryPlayer.inc"', native)
    draw = body(native, "void Player_DrawGameplay(PlayState* play, Player* this,")
    # Match the same predicates regardless of clang-format line wrapping.
    draw = " ".join(draw.split())
    assert "!pyrebornActive && !nightstalkerActive && !zephyrActive && !soulweaverActive && !luminaryActive && localBody" in draw
    assert "!pyrebornActive && !nightstalkerActive && !zephyrActive && !soulweaverActive && !luminaryActive && !waterPreview && localBody" in draw
    assert "if (luminaryBody && cullDList == gCullBackDList)" in draw
    assert draw.index("if (LuminaryEchoTarget") < draw.index("Player_LuminaryDrawEcho")
    assert draw.index("Player_LuminaryDrawEcho") < draw.index("Player_DrawImpl(")
    assert draw.index("LuminaryMaterial_Push") < draw.index("Player_DrawImpl(") < draw.index("LuminaryMaterial_Pop")
    assert "LuminaryDraw(play, this, localBody);" in draw
    assert "Luminary_PoseArm(" in lib and "Hydromancer_PoseArm(" in lib
    # Echo is a non-recursive skeleton-only pass. It never calls normal body
    # overrides/post callbacks, spawns a Player, or writes its real joint table.
    echo = body(lib, "void Player_LuminaryDrawEcho(PlayState* play, Player* p, const Vec3f* target) {")
    echo = " ".join(echo.split())
    assert "memcpy(joints, p->skelAnime.jointTable, sizeof(joints));" in echo
    assert "SkelAnime_DrawFlexLodWithXlu(play, p->skelAnime.skeleton, joints" in echo
    assert "Player_LuminaryEchoLimb, NULL," in echo
    assert echo.count("FrameInterpolation_RecordOpenChild(") == echo.count("FrameInterpolation_RecordCloseChild(") == 1
    assert echo.count("Matrix_Push()") == echo.count("Matrix_Pop()") == 1
    assert echo.count("gSPModelOpacityPush(") == echo.count("gSPModelOpacityPop(") == 2
    assert echo.index("LuminaryMaterial_Push") < echo.index("gSPModelOpacityPush") < echo.index("SkelAnime_DrawFlexLodWithXlu") < echo.index("gSPModelOpacityPop") < echo.index("LuminaryMaterial_Pop")
    assert "2 * matrices * sizeof(Mtx)" in echo
    assert "Player_PostLimbDrawGameplay(" not in echo
    assert "Player_DrawGameplay(" not in echo
    assert "Player_DrawImpl(" not in echo
    assert "gSPModelTintOpacityPush(" not in echo
    assert "Actor_Spawn(" not in echo
    assert ("previousOverride" in echo) if host == "soh" else True
    assert 'Alternative SW97 Spells' in menu and 'gEnhancements.SkijerNEI.AlternativeSW97Spells' in menu
    assert "Light Medallion" in menu and "Hydromancer" in menu and "Luminary" in menu
    print(f"PASS {host}: alternative dispatch/lifecycle, input scope, native material order, isolated destination echo and shared menu")
