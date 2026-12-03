"""Pack the exact application image produced by scripts/build.sh for web/GitHub OTA."""
import argparse
import hashlib
from pathlib import Path
import struct

MAGIC = b"Zolee-eBUS-C6-v1"
MARKER = b"ZEBUS-REL-C6-v1".ljust(16, b"\0")
SLOT_SIZE = 0x1F0000


def package(image: bytes, version: int) -> bytes:
    if not 0 < version <= 0xFFFFFFFF:
        raise ValueError("the release build number must be a positive uint32")
    if len(image) < 256 or len(image) > SLOT_SIZE:
        raise ValueError("invalid application size for the C6 Stick OTA slot")
    if image[0] != 0xE9 or struct.unpack_from("<H", image, 12)[0] != 13:
        raise ValueError("input must be an ESP32-C6 application image")
    if MARKER + struct.pack("<I", version) not in image:
        raise ValueError("the application target/version marker does not match the release")
    header = struct.pack("<16sII32s", MAGIC, version, len(image), hashlib.sha256(image).digest())
    return header + image


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("version", type=int)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.write_bytes(package(args.input.read_bytes(), args.version))
