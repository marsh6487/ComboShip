from pathlib import Path
import re
import unittest

from bake_flap import CLIPS, FLIP_LAND_TUCKED


RUNTIME = Path(__file__).resolve().parents[2] / "combo/gameplay/banjo"


class FlapRegistration(unittest.TestCase):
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
