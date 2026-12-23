#!/usr/bin/env python3
"""Execute the actual bounded MM adult presentation/echo helpers with native
command stand-ins, then check ordering at the actual adult mesh call site."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HERE = Path(__file__).resolve().parent
native = (ROOT / "mm/src/overlays/actors/ovl_player_actor/z_player.c").read_text()
lib = (ROOT / "mm/src/code/z_player_lib.c").read_text()
adult = (ROOT / "mm/mods/items/logic/adult_link_render.cpp").read_text()
header = (ROOT / "mm/mods/items/logic/adult_link_render.h").read_text()


def function(source, signature):
    start = source.index(signature)
    brace = source.index("{", start)
    depth = 0
    for i in range(brace, len(source)):
        depth += (source[i] == "{") - (source[i] == "}")
        if not depth:
            return source[start:i+1]
    raise AssertionError(signature)


with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)
    struct_start = header.index("typedef struct {\n    Vec3f echoTarget;")
    struct_end = header.index("} AdultMedallionDrawScope;", struct_start) + len("} AdultMedallionDrawScope;")
    (tmp / "medallion_scope.h").write_text(header[struct_start:struct_end])
    (tmp / "native_extracted.inc").write_text("\n".join(function(native, "void " + name + "(") for name in (
        "Player_AdultMedallionResolve", "Player_AdultMedallionPush", "Player_AdultMedallionFinish")))
    (tmp / "adult_callbacks.inc").write_text("\n".join(function(adult, "static s32 " + name + "(") for name in (
        "AdultLink_MedallionEchoLimb", "AdultLink_SoulweaverEchoLimb")))
    (tmp / "echo_extracted.inc").write_text(function(lib, "void Player_AdultMedallionDrawEcho("))
    exe = tmp / "adult_medallion"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=undefined", "-fno-sanitize-recover=all",
                    "-I", str(ROOT), "-I", str(tmp), str(HERE / "fixture.cpp"), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)

# The native adult/seasonal overlay is early-returned from Player_Draw. Its
# medallion scope must wrap only the intended actual mounted rig with the
# temporary adult expression bindings and existing native camera-plane choice.
draw = function(adult, 'extern "C" void AdultLink_Draw(')
bind = draw.index("savedEyes[i] = sPlayerEyesTextures")
root = draw.index("Matrix_Translate(player->actor.world.pos")
camera = draw.index("if (focus.z < -4.0f)")
resolve = draw.index("Player_AdultMedallionResolve")
echo = draw.index("Player_AdultMedallionDrawEcho(play, player, sSkel")
push = draw.index("Player_AdultMedallionPush")
body = draw.index("Player_DrawImpl(play, sSkel->sh.segment")
finish = draw.index("Player_AdultMedallionFinish")
restore = draw.index("sPlayerEyesTextures[PLAYER_FORM_HUMAN][i] = savedEyes[i]")
custom = draw.index("CustomItems_OverrideDraw(player, play)")
assert root < bind < camera < resolve < echo < push < body < finish < restore < custom
assert "overrideLimbDraw == AdultLink_OverrideLimb" in draw
assert draw.count("Player_AdultMedallionFinish") == draw.count("Player_AdultMedallionPush") == 1
assert "AdultLink_SoulweaverEchoLimb" in draw and "AdultLink_MedallionEchoLimb" in draw
echo_body = function(lib, "void Player_AdultMedallionDrawEcho(")
assert "SkelAnime_DrawFlexLodWithXlu(play, rig->sh.segment, joints, rig->dListCount" in echo_body
assert "echoLimb, NULL, &p->actor, 0" in echo_body
assert "p->skelAnime.skeleton" not in echo_body
print("PASS adult native integration: exact selected mesh and eye binding, camera-plane scope, pure echo callback and ordinary item draw")
