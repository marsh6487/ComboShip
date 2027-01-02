import struct
import tempfile
import unittest
from pathlib import Path
from zipfile import ZipFile

import numpy as np

from bake_carry import ARCHIVE_PREFIX, CLIPS, LIFT_SOCKET, encode_clip, encode_socket, read_packet, write_sidecar


WIRE = np.dtype([("xyz", "<i2", 3), ("rgba", "u1", 4)])
SCALE = 4096


def game_positions(stage):
    return stage[..., (0, 2, 1)] * np.array([1, 1, -1], dtype=stage.dtype)


def sample_writer(output, clip, data, source):
    position = data[f"positions_{clip}"][:, source]
    records = np.zeros(position.shape[:2], dtype=WIRE)
    records["xyz"] = np.rint(game_positions(position) * SCALE)
    output.write(struct.pack("<II", *records.shape) + records.tobytes())


class CarryPackets(unittest.TestCase):
    def setUp(self):
        self.recipe = {
            "POSITION_SCALE": SCALE,
            "WIRE_SAMPLE": WIRE,
            "game_positions": game_positions,
            "write_clip": sample_writer,
        }

    def test_socket_uses_signed_game_axes_and_opaque_records(self):
        points = np.array([[-0.25, 0.125, 0.75], [0.0, -0.25, 0.5]], dtype=np.float32)
        packet = read_packet(encode_socket(self.recipe, points, 2), 1, WIRE)
        np.testing.assert_array_equal(packet[:, 0]["xyz"], [[-1024, 3072, -512], [0, 2048, 1024]])
        np.testing.assert_array_equal(packet[:, 0]["rgba"], np.full((2, 4), 255))
        with self.assertRaisesRegex(ValueError, "every corresponding body pose"):
            encode_socket(self.recipe, points, 3)
        points[1, 1] = np.nan
        with self.assertRaisesRegex(ValueError, "finite XYZ"):
            encode_socket(self.recipe, points, 2)
        points[1, 1] = 9.0
        with self.assertRaisesRegex(ValueError, "coordinate range"):
            encode_socket(self.recipe, points, 2)

    def test_throw_body_retains_sample_order_and_endpoints(self):
        count = CLIPS["carry_throw"][1]
        self.assertEqual((count - 1) * 0.35, 21)
        position = np.zeros((count, 2, 3), dtype=np.float32)
        position[:, 0, 0] = np.arange(count) / SCALE
        position[:, 1, 2] = np.arange(count) * -2 / SCALE
        source = np.array([1, 0, 1])
        data = {"positions_carry_throw": position, "normals_carry_throw": np.zeros_like(position)}
        body = read_packet(encode_clip(self.recipe, data, source, "carry_throw", count), 3, WIRE)
        np.testing.assert_array_equal(body[21]["xyz"], [[0, -42, 0], [21, 0, 0], [0, -42, 0]])
        np.testing.assert_array_equal(body[-1]["xyz"], [[0, -120, 0], [60, 0, 0], [0, -120, 0]])

        def write_with_loop_endpoint(output, clip, samples, order):
            changed = position.copy()
            changed[-1] = changed[0]
            sample_writer(output, clip, {f"positions_{clip}": changed}, order)

        self.recipe["write_clip"] = write_with_loop_endpoint
        with self.assertRaisesRegex(ValueError, "both original endpoints"):
            encode_clip(self.recipe, data, source, "carry_throw", count)

    def test_archive_is_deterministic_and_contains_only_carry_resources(self):
        packets = {ARCHIVE_PREFIX + clip + suffix: f"{clip}{suffix}".encode()
                   for clip in CLIPS for suffix in (".bin", "_socket.bin")}
        packets[LIFT_SOCKET] = b"lift"
        with tempfile.TemporaryDirectory(prefix="banjo-carry-test-") as path:
            target = Path(path) / "carry.o2r"
            write_sidecar(target, packets)
            original = target.read_bytes()
            write_sidecar(target, dict(reversed(list(packets.items()))))
            self.assertEqual(target.read_bytes(), original)
            with ZipFile(target) as archive:
                self.assertEqual(archive.namelist(), sorted(packets))
                self.assertEqual({name: archive.read(name) for name in archive.namelist()}, packets)
            with self.assertRaisesRegex(ValueError, "matching body and socket"):
                write_sidecar(target, {name: data for name, data in packets.items() if name != LIFT_SOCKET})
            self.assertEqual(target.read_bytes(), original)


if __name__ == "__main__":
    unittest.main()
