#!/usr/bin/env python3
"""Engine-independent controls and narrow production adapter source invariants."""
from pathlib import Path
import os
import re
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "zephyr"
    subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-I" + str(root), str(Path(__file__).with_name("test_actions.c")), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
inc = (root / "combo/gameplay/zephyr/ZephyrPlayer.inc").read_text()
assert inc.count("ItemMagic_Consume(") == 1 and inc.count("ItemMagic_HasEnough(") == 1
assert "Actor_Spawn(" not in inc and "CollisionCheck_SetOC(" not in inc
assert not re.search(r"p->actor\.(?:world\.pos|prevPos)(?:\.[xyz])?\s*(?:[+*/-]?=)(?!=)", inc)
assert "Actor_ApplyDamage(" not in inc and "DMG_LIGHT_ARROW" not in inc and "DMG_MAGIC_LIGHT" not in inc
for token in ("HydroEnabled()", "HydroReset(p)", "LuminaryReset(p)", "SoulweaverReset(p)",
              "QUEST_MEDALLION_FOREST", "OOT_QUEST_MEDALLION_FOREST", "ITEM_MEDALLION_FOREST",
              "Player_BanjoHasGameplayInput(play,p)", "ZephyrNativeLaunch(play,p,13.0f)", "ZephyrNativeIsAerial(p)", "ZephyrRoomReady(play)",
              "LuminarySafePoly(play,p->actor.floorPoly", "ZephyrClear(play", "ZephyrDryFloor(play",
              "ZephyrEnemyAllowed", "ZephyrStrikeTargetAllowed", "ZephyrStrikeFrameAllowed(s->frame,play->gameplayFrames)",
              "target==s->intended&&target->id==s->id", "sZephyr.strikes[i].hit.base.atFlags&=~AT_ON",
              "play->state.frames-sZephyr.lastFrame>1", "p->cylinder.base.acFlags&AC_HIT",
              "aerial&&(pad->cur.button&BTN_A)", "p->actor.gravity=oldGravity", "HydroFirstPerson(play)",
              "ZEPHYR_VORTEX_TICKS/2", "sZephyrGlidePose", "sZephyrRisePose", "sZephyrLandPose", "ZephyrWisp"):
    assert token in inc, token
assert "ACTORCAT_BOSS" not in inc
for host in ("soh", "mm"):
    play = (root / host / "src/code/z_play.c").read_text()
    # Native AT dispatch precedes player/actor updates, so the guard accepts N+1 only.
    start = play.index("gameplayFrames++")
    assert start < play.index("CollisionCheck_AT(", start) < play.index("Actor_UpdateAll(", start)
    collision = (root / host / "src/code/z_collision_check.c").read_text()
    assert "Zephyr_CollisionTargetAllowed(" in collision
print("PASS: Zephyr one-time entry, no direct position/actor writes, native aerial integration, next-frame targeted AT, bounded vortex pulses, safe swept movement, local input and R4 glide pose")
