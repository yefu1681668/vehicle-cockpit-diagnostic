"""Prepare a SHE LOAD_KEY command for the S32K144 CSEc secure-boot slots."""
import argparse
from pathlib import Path
import struct

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from cryptography.hazmat.primitives.cmac import CMAC


KEY_IDS = {"master": 0x01, "boot-key": 0x02, "boot-mac": 0x03, "app": 0x04}
PRAM_BASE = 0x14001000
BOOT_SIZE = 0x10000
ENC_CONSTANT = bytes.fromhex("010153484500800000000000000000b0")
MAC_CONSTANT = bytes.fromhex("010253484500800000000000000000b0")


def encrypt(key, mode, data):
    aes = Cipher(algorithms.AES(key), mode).encryptor()
    return aes.update(data) + aes.finalize()


def derive(key, constant):
    """SHE AES Miyaguchi-Preneel with 256-bit key-and-constant input."""
    state = bytes(16)
    for block in (key, constant):
        encrypted = encrypt(state, modes.ECB(), block)
        state = bytes(x ^ y ^ z for x, y, z in zip(state, block, encrypted))
    return state


def make_update(old_key, new_key, counter, uid, key_id, auth_id, attributes):
    # KEY_USAGE=1 selects CMAC. Other attributes are clear with SFE=0.
    m1 = uid + bytes([(key_id << 4) | auth_id])
    data = ((counter << 100) | (attributes << 95)).to_bytes(16, "big") + new_key
    m2 = encrypt(derive(old_key, ENC_CONSTANT), modes.CBC(bytes(16)), data)
    auth = CMAC(algorithms.AES(derive(old_key, MAC_CONSTANT)))
    auth.update(m1 + m2)
    return m1 + m2 + auth.finalize()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("new_key", type=Path, help="16 raw bytes, or the 64 KiB PFlash readback with --boot-key")
    parser.add_argument("output", type=Path, help="GDB source file for an initialized CSEc")
    parser.add_argument("--slot", choices=KEY_IDS, default="app")
    parser.add_argument("--authorizer", choices=KEY_IDS, help="defaults to the selected slot")
    parser.add_argument("--old-key", type=Path, help="authorizing key file; omit for self-authorization of a blank slot")
    parser.add_argument("--boot-protected", action="store_true", help="available for KEY_1")
    parser.add_argument("--boot-key", type=Path, help="calculate BOOT_MAC from PFlash readback using this BOOT_MAC_KEY file")
    parser.add_argument("--counter", type=int, default=1, help="key update counter; increase on rotation")
    parser.add_argument("--uid", type=bytes.fromhex, default=bytes(15), help="15-byte CSEc UID in hex")
    args = parser.parse_args()
    if args.authorizer and args.authorizer != args.slot and not args.old_key:
        parser.error("an external authorizing slot requires --old-key")
    if args.boot_protected and args.slot != "app":
        parser.error("--boot-protected is only supported for the App key")
    if args.boot_key and args.slot != "boot-mac":
        parser.error("--boot-key is only supported for the BOOT_MAC slot")
    try:
        old_key = args.old_key.read_bytes() if args.old_key else b"\xff" * 16
        new_key = args.new_key.read_bytes()
        if args.boot_key:
            boot_key = args.boot_key.read_bytes()
            if len(boot_key) != 16 or len(new_key) != BOOT_SIZE:
                raise ValueError("BOOT_MAC calculation requires a 16-byte boot key and 64 KiB of PFlash")
            cmac = CMAC(algorithms.AES(boot_key))
            cmac.update(struct.pack(">12xI", BOOT_SIZE * 8))
            # The CSEc autonomous flash reader presents the high byte of each word first.
            cmac.update(b"".join(new_key[i:i + 4][::-1] for i in range(0, BOOT_SIZE, 4)))
            new_key = cmac.finalize()
        if len(old_key) != 16 or len(new_key) != 16:
            raise ValueError("each key file must be exactly 16 bytes")
        if len(args.uid) != 15 or not 0 < args.counter < (1 << 28):
            raise ValueError("invalid 15-byte UID or 28-bit key update counter")
        if args.output.resolve() in [p.resolve() for p in (args.new_key, args.old_key, args.boot_key) if p]:
            raise ValueError("output must be separate from key files")
        key_id = KEY_IDS[args.slot]
        auth_id = KEY_IDS[args.authorizer or args.slot]
        attributes = 2 if args.slot == "app" else 0
        if args.boot_protected:
            attributes |= 8
        update = make_update(old_key, new_key, args.counter, args.uid, key_id, auth_id, attributes)
        commands = [
            "if ((*(unsigned char *)0x40020000 & 0x80) == 0) || ((*(unsigned char *)0x40020001 & 0x01) == 0)",
            r'  printf "FTFC busy or CSEc partition unavailable\n"',
            "  quit 1",
            "end",
            "set {unsigned char}0x40020000 = 0x70",
        ]
        for index, (value,) in enumerate(struct.iter_unpack(">I", update), start=4):
            commands.append(f"set {{unsigned int}}0x{PRAM_BASE + index * 4:08x} = 0x{value:08x}")
        commands += [
            f"set {{unsigned int}}0x{PRAM_BASE:08x} = 0x070000{key_id:02x}",
            "set $poll = 100",
            "while ((*(unsigned char *)0x40020000 & 0x80) == 0) && ($poll > 0)",
            "  set $poll = $poll - 1",
            "end",
            "set $erc = *(unsigned int *)0x14001004 >> 16",
            f'printf "CSEc LOAD_KEY {args.slot} ERC=0x%04x\\n", $erc',
            "if ($poll == 0) || ($erc != 1)",
            r'  printf "CSEc key provisioning failed\n"',
            "  quit 1",
            "end",
        ]
        args.output.write_text("\n".join(commands) + "\n", encoding="ascii")
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()

