"""Review authored Living Forest sites against locally owned native archives.

Run with the owner's extracted OOT and MM O2R archives; no game data is stored
in this regression. The archive-free emitter checks are in grass_lod_test.cpp.
"""
import argparse
import math
from pathlib import Path
import re
import struct
from zipfile import ZipFile

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
HEADER = (ROOT / "libultraship/include/fast/FieldGrass.h").read_text()


def placements(table):
    data = HEADER.split(f"{table}[] = {{", 1)[1].split("};", 1)[0]
    return [(int(x), int(y), int(z), float(scale)) for x, y, z, scale in re.findall(
        r"\{\s*(-?\d+),\s*(-?\d+),\s*(-?\d+),\s*([.\d]+)f\s*\}", data
    )]


def collision(archive, path):
    with ZipFile(archive) as entries:
        raw = entries.read(path)
    # Native v0 CollisionHeaderFactory; positions and signed polygon normals.
    count = struct.unpack_from("<I", raw, 76)[0]
    vertices = np.frombuffer(raw, dtype="<i2", count=count * 3, offset=80).reshape(-1, 3).astype(float)
    offset = 80 + count * 6
    count = struct.unpack_from("<I", raw, offset)[0]
    polygons = np.frombuffer(raw, dtype="<i2", count=count * 8, offset=offset + 4).reshape(-1, 8)
    triangles = vertices[polygons[:, 1:4].astype("uint16") & 8191]
    return triangles[polygons[:, 5] > 16000], triangles[np.abs(polygons[:, 5]) <= 16000], triangles[polygons[:, 5] < -16000]


def heights(triangles, points):
    """Return each containing triangle height (NaN for no hit)."""
    a = triangles[:, 0]
    e1, e2 = triangles[:, 1] - a, triangles[:, 2] - a
    delta = points[:, None, :] - a[None, :, [0, 2]]
    det = e1[:, 0] * e2[:, 2] - e1[:, 2] * e2[:, 0]
    with np.errstate(divide="ignore", invalid="ignore"):
        u = (delta[:, :, 0] * e2[:, 2] - delta[:, :, 1] * e2[:, 0]) / det
        v = (e1[:, 0] * delta[:, :, 1] - e1[:, 2] * delta[:, :, 0]) / det
    return np.where((u >= -1e-7) & (v >= -1e-7) & (u + v <= 1 + 1e-7),
                    a[:, 1] + u * e1[:, 1] + v * e2[:, 1], np.nan)


def validate(archive, path, table):
    floor, wall, ceiling = collision(archive, path)
    sites = placements(table)
    assert sites and len({(x // 60, z // 60) for x, _, z, _ in sites}) == len(sites)
    crown = float(re.search(r"ForestTreeCrownReach = ([.\d]+)f", HEADER)[1])
    crown_height = float(re.search(r"ForestTreeCrownHeight = ([.\d]+)f", HEADER)[1])
    clearance = math.inf
    for x, y, z, scale in sites:
        radius = crown * 60 * scale
        top = y + crown_height * 60 * scale
        angle = np.arange(32) * math.tau / 32
        ring = np.array([np.cos(angle), np.sin(angle)]).T
        points = np.concatenate(([[x, z]], np.array([x, z]) + radius * ring))
        support = heights(floor, points)
        assert np.isfinite(support).any(axis=1).all(), (table, x, z, "unsupported crown")
        # Use highest floor, not a submerged or lower overlapping plane.
        support = np.nanmax(support, axis=1)
        assert abs(support[0] - y) <= 2 and abs(support - y).max() <= 12, (table, x, z, "wrong floor")

        # Find the nearest projected wall edge with vertical overlap over the
        # sapling. This includes authored obstacle collision inside a room.
        walls = wall[(wall[:, :, 1].max(axis=1) > y + 10) & (wall[:, :, 1].min(axis=1) < top)]
        if len(walls):
            a = walls[:, :, [0, 2]].reshape(-1, 2)
            b = walls[:, [1, 2, 0], :][:, :, [0, 2]].reshape(-1, 2)
            delta = b - a
            q = np.array([x, z])
            t = np.sum((q - a) * delta, axis=1) / np.maximum(np.sum(delta * delta, axis=1), 1e-9)
            dist = float(np.linalg.norm(a + np.clip(t, 0, 1)[:, None] * delta - q, axis=1).min())
            assert dist > radius, (table, x, z, "wall inside animated crown", dist, radius)
            clearance = min(clearance, dist - radius)

        # No overhead collision inside the sampled vertical envelope.
        overhead = heights(ceiling, points)
        assert not ((overhead > y + 2) & (overhead < top)).any(), (table, x, z, "ceiling inside crown")

        # Preserve full-width crossroads in the actual maze layouts, even if
        # their entire walkable area has a grass texture. Special wide rooms
        # have different entrances so use their known perimeter axes.
        if table == "lostWoodsTrees":
            if x >= -200:
                assert abs(x - round(x / 800) * 800) - radius > 80
                assert abs(z - round(z / 800) * 800) - radius > 80
            else:
                # Direct approach between Kokiri-side and south tunnel.
                # The 80-unit half-width navigation corridor remains open.
                route = np.array([600., -400.])
                delta = np.array([x + 1200., z - 400.])
                t = np.clip(np.dot(delta, route) / np.dot(route, route), 0, 1)
                assert np.linalg.norm(delta - t * route) - radius > 80
        elif table == "mysteryWoodsTrees":
            assert abs(x - round(x / 880) * 880) - radius > 80
            assert abs(z - round(z / 880) * 880) - radius > 80
        else:
            # Sacred Forest Meadow altar at the north end; same native
            # coordinates for both ages, no trees in the north 300 units.
            assert z - radius > -2850 and abs(x) - radius > 150
    print(f"PASS {table}: {len(sites)} native sites; minimum spare wall clearance {clearance:.1f} game units")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("oot", type=Path)
    parser.add_argument("mm", type=Path)
    args = parser.parse_args()
    validate(args.oot, "scenes/shared/spot10_scene/spot10_sceneCollisionHeader_00AC98", "lostWoodsTrees")
    validate(args.oot, "scenes/shared/spot05_scene/spot05_sceneCollisionHeader_003F4C", "sacredMeadowTrees")
    validate(args.mm, "scenes/nonmq/Z2_26SARUNOMORI/Z2_26SARUNOMORICollisionHeader_009190", "mysteryWoodsTrees")
