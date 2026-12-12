#!/usr/bin/env python3
"""Run Banjo's native player adapters with real OoT and MM headers."""

import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]


def function(source, name):
    match = re.search(r"(?m)^(?:static )?\w+\*? +" + re.escape(name) + r"\([^;{}]*\)\s*\{", source)
    if match is None:
        raise ValueError(f"Missing native player function {name}")
    return source[match.start():block_end(source, match.end())]


def block_end(source, end):
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return end


def native_adapters(game):
    game_root = ROOT / game
    source = (game_root / "src/overlays/actors/ovl_player_actor/z_player.c").read_text()
    names = (["func_8082DA90", "Player_StopHorizontalMovement", "func_80834CD0", "func_80834D50"]
             if game == "mm" else ["Player_SetupGroundJump"])
    names += ["Player_SetupGroundRoll", "Player_CalcSpeedAndYawFromControlStick", "Player_GetMovementSpeedAndYaw"]
    names += ["Player_BanjoIsLocomotion", "Player_BanjoHasGameplayInput"]
    names += ["Player_BanjoSupportsCarriedActor", "Player_BanjoCarriedActor", "Player_BanjoPlaceDroppedCrate",
              "BanjoMask_GetCarryPose", "BanjoMask_SyncCarrySocket"]
    if game == "mm":
        names += ["Player_BanjoHasFreeMotion"]
    names += ["Player_BanjoIsAerial", "Player_BanjoIsLanding", "Player_BanjoHasContextAction", "Player_BanjoCanTakeOff",
              "Player_BanjoTakeOff", "Player_BanjoAirHit", "Player_BanjoCanRoll", "Player_BanjoIsCommandRoll",
              "Player_BanjoEndRoll", "Player_BanjoStartRoll"]
    definitions = re.findall(r"(?m)^#define SPEED_MODE_LINEAR[^\n]*$", source)
    definitions += re.findall(r"(?m)^static (?:const \w+\*|u32) sBanjoCarrySocket\w+;$", source)
    definitions.append("static void Player_BanjoRoll(Player* player, PlayState* play);")
    landing_rows = ["PLAYER_ANIMGROUP_short_landing", "PLAYER_ANIMGROUP_landing", "PLAYER_ANIMGROUP_landing_roll"]
    initializers = []
    for group in landing_rows:
        row = re.search(rf"\b{group}(?: \*/)?\s*(\{{[^}}]+\}}),", source)
        if row is None:
            raise ValueError(f"Missing {game} animation row {group}")
        initializers.append(f"    [{group}] = {row[1]},")
    animation, table = (("PlayerAnimationHeader", "D_8085BE84") if game == "mm"
                        else ("LinkAnimationHeader", "D_80853914"))
    definitions.append("\n".join([f"static {animation}* {table}[PLAYER_ANIMGROUP_MAX][PLAYER_ANIMTYPE_MAX] = {{",
                                  *initializers, "};"]))
    if game == "soh":
        definitions += re.findall(r"(?m)^(?:#define GET_PLAYER_ANIM\([^\n]+|static ColliderCylinder sBanjoAirAttack;)$",
                                  source)
        roll_collider = re.search(r"(?ms)^static ColliderCylinder sBanjoRollAttack;\n"
                                  r"static ColliderCylinderInit sBanjoRollAttackInit = \{.*?^\};", source)
        if roll_collider is None:
            raise ValueError("Missing OoT Banjo roll collider")
        definitions.append(roll_collider[0])
    bodies = "\n\n".join(function(source, name) for name in names)
    roll = "\n\n".join(function(source, name) for name in ("Player_BanjoRegisterRollAttack", "Player_BanjoRoll"))
    adapter_end = source.index('#include "combo/gameplay/banjo/BanjoPlayer.inc"')
    adapter_start = source.rindex("#define BANJO_PLAYER_HOST ", 0, adapter_end)
    adapter_end = source.index("\n", adapter_end)
    adapters = source[adapter_start:adapter_end]
    interactions = (game_root / ("2s2h" if game == "mm" else "soh") / "Enhancements/Gameplay/BanjoMask.c").read_text()
    interaction_gate = interactions.split("#define BANJO_CAN_DRAW_INTERACTION", 1)[1].split("#define", 1)[0]
    interaction = function(interactions, "BanjoHostInteraction")
    actions = sorted(set(re.findall(r"\bPlayer_Action_\w+\b", bodies + adapters + roll + interaction)))
    stubs = "\n".join(f"HOST_ACTION({action})" for action in actions)
    stubs += "\nvoid Player_SetupTalk(PlayState* play, Player* player) {}"
    dispatch = function(source, "Player_DispatchAction") if game == "soh" else ""
    return "\n\n".join(["\n".join(definitions), stubs, bodies, adapters, roll, dispatch,
                          '#include "combo/gameplay/banjo/BanjoHdMotion.h"',
                          "#define BANJO_CAN_DRAW_INTERACTION" + interaction_gate, interaction]) + "\n"


def check_host_controls(cc, work):
    drop_unused = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
    for game, standard, host in (("soh", "gnu2x", "soh"), ("mm", "gnu17", "2s2h")):
        directory = work / f"host-controls-{game}"
        directory.mkdir()
        (directory / "banjo_native_adapters.inc").write_text(native_adapters(game))
        game_root = ROOT / game
        bomb_actor = game_root / "src/overlays/actors/ovl_En_Bom"
        includes = (directory, ROOT, ROOT / "libultraship/include", game_root, bomb_actor,
                    *(game_root / path for path in ("include", "include/PR", "src", "assets", host, "mods")))
        flags = [f"-std={standard}", "-ffunction-sections", "-fdata-sections", drop_unused,
                 "-DF3DEX_GBI_2", "-DGBI_FLOAT_MTX", "-DGBI_S32_VTX", "-DLOG_LEVEL_GAME_PRINTS=6",
                 '-DCVAR_PREFIX_ENHANCEMENT="gEnhancements"', '-DCVAR_PREFIX_CHEAT="gCheats"',
                 '-DCVAR_PREFIX_COSMETIC="gCosmetics"',
                 "-DCONTROLLERBUTTONS_T=uint32_t", f"-D{game.upper()}_BUILD_DLL",
                 "-Wno-int-conversion", "-Wno-incompatible-pointer-types",
                 *(f"-I{path}" for path in includes)]
        if game == "mm":
            for header in ("ultra64.h", "global.h", "z64.h", "macros.h", "functions.h", "variables.h"):
                flags.extend(("-include", str(game_root / "include" / header)))
        for mode, definitions in (("standalone", ()), ("combo", ("-DCOMBO_BUILD",))):
            exe = directory / (mode + (".exe" if os.name == "nt" else ""))
            subprocess.run([*cc, *flags, *definitions, str(HERE / "host_controls_test.c"),
                            str(bomb_actor / "z_en_bom.c"), str(game_root / "src/code/z_collision_check.c"),
                            "-lm", "-o", str(exe)],
                           check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="banjo-host-controls-") as temporary:
        check_host_controls(shlex.split(os.environ.get("CC", "cc")), Path(temporary))
