import struct
import tempfile
import unittest
from pathlib import Path
from zipfile import ZipFile

import numpy as np

from bake_roll import ROLL_PATH, check_layout, encode_roll, read_packet, write_sidecar


WIRE = np.dtype([("xyz", "<i2", 3), ("rgba", "u1", 4)])
SCALE = 4096


def game_positions(position):
    return position[..., (0, 2, 1)] * np.array([1, 1, -1])


def sample_writer(destination, clip, samples, source):
    position = samples[f"positions_{clip}"][:, source]
    packet = np.empty(position.shape[:2], dtype=WIRE)
    packet["xyz"] = np.rint(game_positions(position) * SCALE)
    packet["rgba"] = 255
    destination.write(struct.pack("<II", *packet.shape) + packet.tobytes())


class RollPacketTest(unittest.TestCase):
    def setUp(self):
        self.recipe = {"WIRE_SAMPLE": WIRE, "POSITION_SCALE": SCALE,
                       "game_positions": game_positions, "write_clip": sample_writer}
        self.source = np.array([2, 0, 1, 2])
        self.uv = np.array([(70, 10), (12, 60), (30, 20), (25, 80)], dtype="<i2")
        self.neutral = np.array([(0, 0, .25), (.5, 0, .125), (0, -.25, .5)])
        idle = np.empty((2, len(self.source)), dtype=WIRE)
        idle["xyz"] = np.rint(game_positions(self.neutral[self.source]) * SCALE)
        idle["rgba"] = 255
        self.idle = struct.pack("<II", *idle.shape) + idle.tobytes()
        phases = self.neutral + np.linspace(0.0, 1.0, 3)[:, None, None] * (0, 0, .75)
        self.samples = {"positions_roll": phases, "normals_roll": np.zeros_like(phases)}

    def test_layout_rejects_permuted_uv_or_vertex_order(self):
        check_layout(self.recipe, self.source, self.uv, self.neutral, self.uv.tobytes(), self.idle)
        with self.assertRaisesRegex(ValueError, "packed UV order"):
            check_layout(self.recipe, self.source, self.uv[::-1], self.neutral, self.uv.tobytes(), self.idle)
        with self.assertRaisesRegex(ValueError, "neutral vertices"):
            check_layout(self.recipe, self.source[::-1], self.uv, self.neutral, self.uv.tobytes(), self.idle)

    def test_sidecar_preserves_one_shot_phase_without_a_wrap_frame(self):
        clip = encode_roll(self.recipe, self.samples, self.source)
        packet = read_packet(clip, len(self.source), WIRE)
        self.assertEqual(packet.shape, (3, 4))
        self.assertEqual(packet[0]["xyz"][0].tolist(), [0, 2048, 1024])
        self.assertEqual(packet[1]["xyz"][0].tolist(), [0, 3584, 1024])
        self.assertEqual(packet[-1]["xyz"][0].tolist(), [0, 5120, 1024])
        with tempfile.TemporaryDirectory() as directory:
            target = Path(directory) / "roll.o2r"
            write_sidecar(target, clip)
            first = target.read_bytes()
            write_sidecar(target, clip)
            self.assertEqual(target.read_bytes(), first)
            with ZipFile(target) as archive:
                self.assertEqual(archive.namelist(), [ROLL_PATH])
                self.assertEqual(archive.read(ROLL_PATH), clip)

    def test_encode_rejects_a_writer_that_wraps_to_the_first_frame(self):
        def writes_loop(destination, clip, samples, source):
            positions = samples["positions_roll"].copy()
            positions[-1] = positions[0]
            sample_writer(destination, clip, {**samples, "positions_roll": positions}, source)

        self.recipe["write_clip"] = writes_loop
        with self.assertRaisesRegex(ValueError, "one-shot clip endpoint"):
            encode_roll(self.recipe, self.samples, self.source)


if __name__ == "__main__":
    unittest.main()
