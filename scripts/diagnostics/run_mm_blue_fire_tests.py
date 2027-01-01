#!/usr/bin/env python3
"""Exercise the real MM bottle pour, native flame actor and Smithy ice melt."""

import os
from pathlib import Path
import re
import tempfile

from run_mm_din_fire_tests import FLAGS, ROOT, run
from run_time_pedestal_tests import functions


def extract(file, names):
    source = (ROOT / 'mm' / file).read_text()
    bodies = functions(source, names)
    return '\n'.join(bodies[name] for name in names)


def gameplay_source():
    player = (ROOT / 'mm/src/overlays/actors/ovl_player_actor/z_player.c').read_text()
    ice = (ROOT / 'mm/src/overlays/actors/ovl_Obj_Ice_Poly/z_obj_ice_poly.c').read_text()
    parts = [
        player[player.index('typedef enum AnimSfxType'):player.index('/* action funcs */')],
        re.search(r'typedef struct struct_8085D80C \{.*?\} struct_8085D80C;', player, re.S)[0],
        re.search(r's8 sItemItemActions\[\] = \{.*?^\};', player, re.S | re.M)[0],
        functions(player, ['Player_Action_70'])['Player_Action_70'],
        re.search(r'static ColliderCylinderInit sCylinderInit1 = \{.*?^\};', ice, re.S | re.M)[0],
        re.search(r'static ColliderCylinderInit sCylinderInit2 = \{.*?^\};', ice, re.S | re.M)[0],
        extract('src/code/z_lib.c', ['Math_Vec3s_ToVec3f']),
        extract('src/code/sys_math3d.c', ['Math3D_CylVsCylOverlapCenterDist']),
        extract('src/code/z_collision_check.c', ['CollisionCheck_IsElementNotAT', 'CollisionCheck_IsElementNotAC',
                                                'CollisionCheck_NoSharedFlags', 'CollisionCheck_SetBounce',
                                                'CollisionCheck_SetATvsAC', 'CollisionCheck_CylindersApart',
                                                'CollisionCheck_AC_CylVsCyl']),
        extract('src/code/din_fire_sword.c', ['DinFireSword_IsFireHit']),
        '\n'.join(functions(ice, ['ObjIcePoly_Init', 'func_80931A38', 'func_80931E58', 'func_80931EEC']).values()),
    ]
    return '\n\n'.join(parts)


def main():
    give = (ROOT / 'mm/2s2h/Rando/GiveItem.cpp').read_text()
    assert re.search(r'case RI_OOT_BOTTLE_BLUE_FIRE:\s+Bottle_GiveBottle\(ITEM_BLUE_FIRE\);', give)
    with tempfile.TemporaryDirectory(prefix='mm-blue-fire-') as directory:
        path = Path(directory)
        (path / 'blue_fire_native.inc').write_text(gameplay_source())
        for combined in (False, True):
            flags = [arg for arg in FLAGS if arg != '-DCOMBO_BUILD' or combined]
            binary = path / ('combo' if combined else 'solo')
            run(os.environ.get('CC', 'cc'), *flags, '-I' + directory,
                'mm/tests/blue_fire_bottle_test.c', 'mm/src/overlays/actors/ovl_En_Blue_Fire/z_en_blue_fire.c',
                '-lm', '-o', str(binary))
            run(str(binary))


if __name__ == '__main__':
    main()
