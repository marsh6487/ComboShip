#!/usr/bin/env python3
"""Cross-host native dispatch, scoped role materials, and visual-only echo checks.

This verifies the source wiring, not actual in-game controls, animation or rendering.
"""
from pathlib import Path
import math
import os
import re
import subprocess
import tempfile
import textwrap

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


def assert_order(source, *tokens):
    positions = [source.index(token) for token in tokens]
    assert positions == sorted(positions), tokens


def test_yaw_basis(echo, game):
    # Exercise the exact production arithmetic with a fixture basis. The
    # pre-rotation must preserve scale and Y, and must not rotate translation.
    arithmetic = echo[echo.index("const MtxF original = transform;"):echo.index("transform.xw += target->x")]
    harness = """
    #include <assert.h>
    #include <math.h>
    typedef struct { float xx, yx, zx, wx, xy, yy, zy, wy, xz, yz, zz, wz, xw, yw, zw, ww; } MtxF;
    static MtxF rotate(MtxF transform, float c, float sn) {
        %s
        return transform;
    }
    int main(void) {
        MtxF input = { .xx=2, .yy=3, .zz=4, .xw=21, .yw=32, .zw=43, .ww=1 };
        MtxF q = rotate(input, 0, 1);
        assert(fabsf(q.xx) < 0.0001f && fabsf(q.zx + 2) < 0.0001f);
        assert(fabsf(q.yy - 3) < 0.0001f && fabsf(q.xz - 4) < 0.0001f);
        assert(q.xw == 21 && q.yw == 32 && q.zw == 43 && q.ww == 1);
        q = rotate(input, 1, 0);
        assert(q.xx == 2 && q.yy == 3 && q.zz == 4);
        return 0;
    }
    """
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        c_file = tmp / "echo_yaw.c"
        c_file.write_text(textwrap.dedent(harness % arithmetic))
        binary = tmp / "echo_yaw"
        subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                        str(c_file), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
    print(f"PASS {game}: production echo basis pre-rotation, scale and translation preservation")


for host in ("soh", "mm"):
    native = (root / host / "src/overlays/actors/ovl_player_actor/z_player.c").read_text()
    lib = (root / host / "src/code/z_player_lib.c").read_text()
    menu = (root / ("soh/soh/SohGui/SohMenuNEI.cpp" if host == "soh" else "mm/2s2h/BenGui/BenMenu.cpp")).read_text()

    use = body(native, "void Player_UseItem(PlayState* play, Player* this, " +
               ("s32 item) {" if host == "soh" else "ItemId item) {"))
    assert_order(use, "if (SoulweaverUseItem", "if (LuminaryUseItem", "if (HydroUseItem")
    init = body(native, "void Player_Init(Actor* thisx, " +
                ("PlayState* play2) {" if host == "soh" else "PlayState* play) {"))
    destroy = body(native, "void Player_Destroy(Actor* thisx, PlayState* play) {")
    for fn in (init, destroy):
        assert_order(fn, "SoulweaverReset((Player*)thisx);", "LuminaryReset((Player*)thisx);",
                     "HydroReset((Player*)thisx);")
    update = body(native, "void Player_Update(Actor* thisx, PlayState* play) {")
    assert_order(update, "HydroBeginInput(play, this);", "LuminaryBeginInput(play, this);",
                 "SoulweaverBeginInput(play, this);", "Player_BanjoBeginInput(play, this);")
    assert_order(update, "Player_BanjoEndInput(play, this);", "SoulweaverEndInput(play, this);",
                 "LuminaryEndInput(play, this);", "HydroEndInput(play, this);")
    assert re.search(r'#include "combo/gameplay/hydromancer/HydromancerPlayer.inc"\s*'
                     r'#include "combo/gameplay/luminary/LuminaryPlayer.inc"\s*'
                     r'#include "combo/gameplay/soulweaver/SoulweaverPlayer.inc"', native)
    draw = body(native, "void Player_DrawGameplay(PlayState* play, Player* this,")
    # Match the same predicates regardless of clang-format line wrapping.
    draw = " ".join(draw.split())
    assert "soulweaverActive = !pyrebornActive && !nightstalkerActive && !zephyrActive && localBody && SoulweaverActive(this)" in draw
    assert "luminaryActive = !pyrebornActive && !nightstalkerActive && !zephyrActive && !soulweaverActive && localBody" in draw
    assert "!pyrebornActive && !nightstalkerActive && !zephyrActive && !soulweaverActive && !luminaryActive && localBody" in draw
    assert "!pyrebornActive && !nightstalkerActive && !zephyrActive && !soulweaverActive && !luminaryActive && !waterPreview && localBody" in draw
    assert "if (soulweaverBody && cullDList == gCullBackDList)" in draw
    assert "SoulweaverEchoTarget(this, &target, &yaw, &opacity) && opacity > 0" in draw
    assert_order(draw, "Player_SoulweaverDrawEcho", "SOULWEAVER_MATERIAL_ACTIVE",
                 "gSPModelOpacityPush(POLY_OPA_DISP++, soulweaverOpacity)", "Player_DrawImpl(",
                 "gSPModelOpacityPop(POLY_OPA_DISP++)", "SoulweaverMaterial_Pop",
                 "SoulweaverDraw(play, this, localBody)")
    assert draw.count("gSPModelOpacityPush(") == draw.count("gSPModelOpacityPop(") == 2
    assert draw.count("if (soulweaverOpacity < 255)") == 2
    assert native.count('combo/gameplay/soulweaver/SoulweaverPlayer.inc') == 1
    assert "Soulweaver_PoseArm(" in lib

    # Companion renderer copies joints, uses the mounted skeleton and no live
    # player post-limb callback, and balances role, opacity, and matrix scopes.
    echo = body(lib, "void Player_SoulweaverDrawEcho(PlayState* play, Player* p, const Vec3f* target, s16 yaw, u8 opacity) {")
    pose = body(lib, "static s32 Player_SoulweaverEchoLimb(")
    assert "Soulweaver_PoseArm(" in pose and "Player_LuminaryEchoLimb(" in pose
    assert "if (opacity == 0) return;" in " ".join(echo.split())
    assert "p != GET_PLAYER(play)" in echo
    assert "memcpy(joints, p->skelAnime.jointTable, sizeof(joints));" in echo
    assert "SkelAnime_DrawFlexLodWithXlu(play, p->skelAnime.skeleton, joints" in echo
    assert "Player_SoulweaverEchoLimb, NULL," in " ".join(echo.split())
    assert echo.count("FrameInterpolation_RecordOpenChild(") == echo.count("FrameInterpolation_RecordCloseChild(") == 1
    assert echo.count("Matrix_Push()") == echo.count("Matrix_Pop()") == 1
    assert echo.count("gSPModelOpacityPush(") == echo.count("gSPModelOpacityPop(") == 2
    assert_order(echo, "SOULWEAVER_MATERIAL_ECHO", "gSPModelOpacityPush",
                 "SkelAnime_DrawFlexLodWithXlu", "gSPModelOpacityPop", "SoulweaverMaterial_Pop")
    assert "2 * matrices * sizeof(Mtx)" in echo
    for excluded in ("Player_PostLimbDrawGameplay(", "Player_DrawGameplay(", "Player_DrawImpl(",
                     "gSPModelTintOpacityPush(", "Actor_Spawn(", "CollisionCheck_SetAT(", "CollisionCheck_SetAC("):
        assert excluded not in echo and excluded not in pose
    if host == "soh":
        assert "play->flexLimbOverrideMTX = previousOverride" in echo
    test_yaw_basis(echo, host)
    assert "Alternative SW97 Spells" in menu
    assert ".CVar(\"gEnhancements.SkijerNEI.AlternativeSW97Spells\")" in menu
    assert "Spirit Medallion" in menu and "Soulweaver" in menu and "R+B: swap" in menu
    assert menu.count('"gEnhancements.SkijerNEI.AlternativeSW97Spells"') == 1
    print(f"PASS {host}: entry/cleanup, input restoration, mutually exclusive body scopes, harmless copper-amber echo and shared menu")
