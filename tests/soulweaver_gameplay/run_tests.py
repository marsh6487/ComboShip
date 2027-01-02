#!/usr/bin/env python3
"""Engine-independent action rules plus narrow production adapter invariants."""
from pathlib import Path
import os, subprocess, tempfile
root=Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/"soulweaver"
    subprocess.run([os.environ.get("CC","cc"),"-std=c11","-Wall","-Wextra","-Werror","-I"+str(root),
                    str(Path(__file__).with_name("test_actions.c")),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
inc=(root/"combo/gameplay/soulweaver/SoulweaverPlayer.inc").read_text()
assert inc.count("ItemMagic_Consume(")==1 and inc.count("ItemMagic_HasEnough(")==1
assert "Actor_Spawn(" not in inc and "CollisionCheck_SetOC(" not in inc
for token in ("HydroEnabled()", "HydroReset(p)", "LuminaryReset(p)", "QUEST_MEDALLION_SPIRIT",
              "OOT_QUEST_MEDALLION_SPIRIT", "ITEM_MEDALLION_SPIRIT", "LuminaryValidateTargetContext",
              "LuminarySafePoly(play,p->actor.floorPoly", "SoulweaverCheckSwap", "SoulweaverCanSwap",
              "SoulweaverValidate(play,p,sSoulweaver.swapTarget,dest,1,1)",
              "SoulweaverValidate(play,p,sSoulweaver.target,&target,1,1)", "SwitchHook_ShiftActorColliders",
              "play->state.frames-sSoulweaver.lastFrame>1", "p->cylinder.base.acFlags&AC_HIT",
              "SoulweaverStopBolts()", "bolt->hit.base.atFlags&=~AT_ON", "BgCheck_SphVsFirstPoly",
              "SoulweaverActions_Tick", "SOUL_START_SWAP", "SOUL_COMMIT_SWAP", "SoulweaverRibbon"):
    assert token in inc, token
assert "DMG_LIGHT_ARROW" not in inc and "DMG_MAGIC_LIGHT" not in inc
print("PASS: Soulweaver entry only magic, inert echo, native collision sweeps, safe swap/placement, interruption and bounded original ribbons")
