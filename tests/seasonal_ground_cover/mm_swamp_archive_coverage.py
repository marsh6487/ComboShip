"""Optional native-archive audit: python .../mm_swamp_archive_coverage.py /path/to/mm.o2r.
Reads the authorized archive without extracting, modifying or distributing any assets.
"""
from collections import Counter
from pathlib import Path
import re
import struct
import sys

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/woods_mystery"))
from scene_assets import Resources, commands

archive = Resources(sys.argv[1])
regions = {
    "20SICHITAI": (3, {"Z2_20SICHITAI_room_00Tex_01CB88", "Z2_20SICHITAITex_00F360",
                       "Z2_20SICHITAI_room_02Tex_00DCE0"}, {"scene_texture_06_Tex_004C60"}),
    "20SICHITAI2": (3, {"Z2_20SICHITAI2Tex_00D8F0"}, {"scene_texture_06_Tex_004C60"}),
    "24KEMONOMITI": (1, {"Z2_24KEMONOMITITex_002730"}, {"scene_texture_08_Tex_004800"}),
    "21MITURINMAE": (1, set(), set()),
    "26SARUNOMORI": (0, set(), {"scene_texture_06_Tex_004460"}),
    "ROMANYMAE": (0, set(), {"scene_texture_08_Tex_004800"}),
}


def collision(data):
    offset = 76

    def read(fmt):
        nonlocal offset
        values = struct.unpack_from("<" + fmt, data, offset)
        offset += struct.calcsize("<" + fmt)
        return values

    for item_size in (6, 16, 8, 8, 6):
        count, = read("I")
        offset += item_size * count
    count, = read("I")
    return [read("5hI") for _ in range(count)]


for scene, (box_count, water, grass) in regions.items():
    prefix = "scenes/nonmq/Z2_" + scene + "/"
    coll = [name for name in archive.files if name.startswith(prefix) and
            "CollisionHeader" in name and not name.endswith(".meta")]
    assert len(coll) == 1
    boxes = collision(archive.get(coll[0]))
    assert len(boxes) == box_count
    water_hits = Counter()
    grass_hits = Counter()
    for path, data in archive.files.items():
        if not path.startswith(prefix) or not re.search(r"room_\d+DL_", path):
            continue
        if not any(cmd[1] in (5, 6) for cmd in commands(data)):
            continue
        for tri in archive.mesh(path):
            if tri["path"] != path or not tri["texture"]:
                continue
            leaf = tri["texture"].split("/")[-1]
            if leaf not in water | grass:
                continue
            v = tri["v"][:, :3]
            n = np.cross(v[1] - v[0], v[2] - v[0])
            if n[1] == 0 or n[0] ** 2 + n[2] ** 2 > .16 * n[1] ** 2:
                continue
            if leaf in water:
                level = -190 if scene == "24KEMONOMITI" else 0
                if np.all(np.abs(v[:, 1] - level) <= 3):
                    water_hits[leaf] += 1
            if leaf in grass:
                grass_hits[leaf] += 1
    assert set(water_hits) == water, (scene, water_hits)
    assert set(grass_hits) == grass, (scene, grass_hits)
    print(scene, "water boxes:", len(boxes), "water triangles:", sum(water_hits.values()),
          "shared floor triangles:", sum(grass_hits.values()))

for asset in ("gWoodfallSceneryPoisonWaterDL", "gWoodfallSceneryDynamicPoisonWaterDL",
              "gWoodfallSceneryPurifiedWaterDL", "gWoodfallSceneryFloorDL",
              "gWoodfallSceneryPoisonWaterDamageCol"):
    assert archive.get("objects/object_mtoride/" + asset), asset
print("PASS native archive: all regional pools and shared floor materials; Woodfall actor assets exist")
