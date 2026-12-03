import hashlib
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from package_ota import MAGIC, MARKER, SLOT_SIZE, package


class PackageTests(unittest.TestCase):
    def setUp(self):
        self.payload = bytearray(1024)
        self.payload[0] = 0xE9
        struct.pack_into("<H", self.payload, 12, 13)
        self.payload[984:1004] = MARKER + struct.pack("<I", 43)

    def test_header_matches_payload(self):
        wrapped = package(self.payload, 43)
        self.assertEqual(wrapped[56:], self.payload)
        self.assertEqual(struct.unpack("<16sII32s", wrapped[:56]),
                         (MAGIC, 43, len(self.payload), hashlib.sha256(self.payload).digest()))

    def test_reject_invalid_builds_and_images(self):
        for version in (0, 44, 2**32):
            with self.subTest(version=version), self.assertRaises(ValueError):
                package(self.payload, version)
        wrong_target, missing_marker = self.payload[:], self.payload[:]
        wrong_target[12] = 12
        missing_marker[984] = 0
        for image in (wrong_target, missing_marker, self.payload[:50], self.payload + bytes(SLOT_SIZE)):
            with self.subTest(length=len(image)), self.assertRaises(ValueError):
                package(image, 43)


if __name__ == "__main__":
    unittest.main()
