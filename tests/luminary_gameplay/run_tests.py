#!/usr/bin/env python3
"""Validate engine-independent production action policy and fail-closed host hookups."""
from pathlib import Path
import tempfile, os, subprocess
root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "luminary"
    subprocess.run([os.environ.get("CC","cc"),"-std=c11","-Wall","-Wextra","-Werror",
                    "-I"+str(root),str(Path(__file__).with_name("test_actions.c")),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
inc = (root / "combo/gameplay/luminary/LuminaryPlayer.inc").read_text()
assert inc.count("ItemMagic_Consume(")==1 and inc.count("ItemMagic_HasEnough(")==1
for token in ("HydroEnabled()", "HydroReset(p)", "CHECK_QUEST_ITEM(QUEST_MEDALLION_LIGHT)",
              "OOT_QUEST_MEDALLION_LIGHT", "DMG_MAGIC_LIGHT", "DMG_LIGHT_ARROW", "CollisionCheck_SetAT",
              "BgCheck_EntityLineTest1", "BgCheck_EntityCheckCeiling", "BgCheck_SphVsFirstPoly",
              "BGCHECK_SCENE", " WaterBox_GetSurface1", "SurfaceType_GetSceneExitIndex", "LuminaryDoorClear",
              "play->roomList.count != 1", "play->numRooms != 1", "LuminaryValidateTarget",
              "play->state.frames-sLuminary.lastFrame>1", "p->cylinder.base.acFlags&AC_HIT",
              "pad->rel.button&BTN_B", "pad->rel.button&BTN_R"):
    assert token.strip() in inc, token
for host in ("soh","mm"):
    source = (root/host/"src/overlays/actors/ovl_player_actor/z_player.c").read_text()
    for name in ("LuminaryUseItem", "LuminaryBeginInput", "LuminaryEndInput", "LuminaryReset",
                 "LuminaryBodyReady", "LuminaryDraw", "LuminaryEchoTarget", "LuminaryPlayer.inc"):
        assert name in source,(host,name)
    assert source.index("if (LuminaryUseItem(play, this, item))") < source.index("if (HydroUseItem(play, this, item))")
print("PASS: both native light-spell hooks, entry payment, light-class collision, safe landing/room checks")
