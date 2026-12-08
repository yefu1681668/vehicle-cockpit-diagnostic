"""Create a slot-bound S32K144 App firmware package with a CSEc AES-CMAC tag."""
import argparse
from pathlib import Path
import struct

from cryptography.hazmat.primitives.cmac import CMAC
from cryptography.hazmat.primitives.ciphers import algorithms


SLOT_ADDRESSES = {"A": 0x10000, "B": 0x48000}
SLOT_SIZE = 0x38000
FOOTER_SIZE = 32


def pack(image: bytes, slot: str, key: bytes) -> bytes:
    base = SLOT_ADDRESSES[slot]
    if len(key) != 16:
        raise ValueError("KEY_1 file must contain exactly 16 raw bytes")
    if not 8 <= len(image) <= SLOT_SIZE - FOOTER_SIZE:
        raise ValueError("image does not fit in the slot")
    stack, reset = struct.unpack_from("<II", image)
    if (not 0x1FFF8000 < stack <= 0x20007000 or stack % 8
            or reset % 2 != 1 or not base <= (reset & ~1) < base + len(image)):
        raise ValueError(f"invalid initial vectors for Slot {slot} at 0x{base:08X}")
    descriptor = struct.pack("<4sIII", b"SEC1", base, len(image), 1)
    covered = image.ljust(SLOT_SIZE - FOOTER_SIZE, b"\xFF") + descriptor
    cmac = CMAC(algorithms.AES(key))
    cmac.update(covered)
    return covered + cmac.finalize()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("slot", choices=SLOT_ADDRESSES)
    parser.add_argument("image", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--key-file", required=True, type=Path)
    args = parser.parse_args()
    if args.image.resolve() == args.output.resolve():
        parser.error("input and output must be different files")
    try:
        package = pack(args.image.read_bytes(), args.slot, args.key_file.read_bytes())
        args.output.write_bytes(package)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    print(f"Slot {args.slot} at 0x{SLOT_ADDRESSES[args.slot]:08X}: {args.output} ({len(package)} bytes)")


if __name__ == "__main__":
    main()
