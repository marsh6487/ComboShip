from pathlib import Path
import re
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

from bake_flap import CLIPS, FLIP_LAND_TUCKED, replace_clips, selected_clips
from flip_body import flip_body_pose


RUNTIME = Path(__file__).resolve().parents[2] / "combo/gameplay/banjo"


class FlapRegistration(unittest.TestCase):
    def test_backflip_only_preserves_the_flap_packets(self):
        self.assertEqual(set(selected_clips(True)), {"flip_enter", "flip_hold", "flip_exit"})
        self.assertEqual(selected_clips(False), CLIPS)

    def test_backflip_body_handoffs(self):
        hold = flip_body_pose("flip_hold", 0.0)
        self.assertEqual(flip_body_pose("flip_enter", 0.7866), hold)
        self.assertEqual(flip_body_pose("flip_hold", 1.0), hold)
        self.assertEqual(flip_body_pose("flip_exit", 0.0), hold)
        self.assertEqual(flip_body_pose("flip_exit", 1.0), flip_body_pose("flip_enter", 0.8566))

    def test_replacement_preserves_other_actions(self):
        with TemporaryDirectory() as directory:
            original = Path(directory) / "actions.o2r"
            with ZipFile(original, "w") as archive:
                archive.writestr("flip_enter.bin", b"old flip")
                archive.writestr("flap.bin", b"accepted flap")
            self.assertEqual(replace_clips(original, {"flip_enter.bin": b"new flip"}),
                             {"flip_enter.bin": b"new flip", "flap.bin": b"accepted flap"})
            with self.assertRaises(ValueError):
                replace_clips(original, {"flip_exit.bin": b"missing clip"})

    def test_staged_packets_are_optional_and_addressable(self):
        archive = (RUNTIME / "BanjoHdArchive.cpp").read_text(encoding="utf-8")
        draw = (RUNTIME / "BanjoHdDraw.inc").read_text(encoding="utf-8")
        for name in (*CLIPS, FLIP_LAND_TUCKED):
            with self.subTest(packet=name):
                wire_entry = rf'BANJO_HD_ARCHIVE_ROOT "{re.escape(name)}\.bin"'
                self.assertRegex(archive, wire_entry + r",\s*true\s*}")
                self.assertRegex(draw, wire_entry)


if __name__ == "__main__":
    unittest.main()
