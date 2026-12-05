#!/usr/bin/env python3
"""Exercise the production 2Ship bow nock, release and magic helpers."""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

from run_elemental_sword_aura_tests import function
from run_mm_din_fire_tests import FLAGS, ROOT


def main():
    player = (ROOT / "mm/src/overlays/actors/ovl_player_actor/z_player.c").read_text()
    helpers = (ROOT / "mm/mods/items/helpers/equip_helper.c").read_text()
    sw97 = (ROOT / "mm/expansions/sw97/player/sw97_player_behavior.inc.c").read_text()
    production = [
        re.search(r"u16 D_8085CFB0\[\] = \{.*?\n\};", player, re.S)[0],
        re.search(r"u8 sMagicArrowCosts\[\] = \{.*?\n\};", player, re.S)[0],
        re.search(r"static (?:const )?u8 sSw97MagicArrowCosts\[\] = \{[^}]+\};", sw97)[0],
    ]
    production.extend(function(helpers, name) for name in
                      ("ItemMagic_IsInfinite", "ItemMagic_Consume", "ItemMagic_HasEnough"))
    production.extend(function(player, name) for name in
                      ("Player_DetachHeldActor", "func_808305BC", "func_808306F8", "func_80831194"))

    command = shlex.split(os.environ.get("CC", "cc"))
    with tempfile.TemporaryDirectory(prefix="mm-medallion-arrow-magic-") as temp:
        directory = Path(temp)
        (directory / "medallion_arrow_magic_production.inc").write_text("\n\n".join(production) + "\n")
        for combined in (False, True):
            flags = [flag for flag in FLAGS if flag != "-DCOMBO_BUILD" or combined]
            binary = directory / ("combo" if combined else "solo")
            compile_test = subprocess.run(
                [*command, *flags, f"-I{directory}", "mm/tests/medallion_arrow_magic_test.c", "-o", str(binary)],
                cwd=ROOT, capture_output=True, text=True)
            if compile_test.returncode:
                raise RuntimeError(compile_test.stdout + compile_test.stderr)
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
