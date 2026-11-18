"""Export an APP-linked ELF as a backup stored in the rollback Flash partition.

Only Intel HEX storage addresses change. Code retains its APP execution addresses.
No entry record, Bootloader, APP partition or Bank7 metadata is emitted.
"""

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import zlib


def require(condition, message):
    if not condition:
        raise ValueError(message)


def record(kind, address, payload):
    body = bytes([len(payload)]) + address.to_bytes(2, "big") + bytes([kind]) + payload
    return ":" + (body + bytes([-sum(body) & 255])).hex().upper()


def verify_hex(path, expected_base, expected_image):
    """Read back and validate every checksum, address and byte, including EOF."""
    decoded = bytearray()
    base = None
    eof = False
    for line in path.read_text(encoding="ascii").splitlines():
        require(line.startswith(":") and not eof, "Invalid HEX record order")
        raw = bytes.fromhex(line[1:])
        require(len(raw) >= 5 and len(raw) == raw[0] + 5 and sum(raw) % 256 == 0,
                "Invalid HEX length/checksum")
        offset, kind, payload = int.from_bytes(raw[1:3], "big"), raw[3], raw[4:-1]
        if kind == 4:
            require(offset == 0 and len(payload) == 2, "Invalid HEX base record")
            base = int.from_bytes(payload, "big") << 16
        elif kind == 0:
            require(base is not None and base + offset == expected_base + len(decoded),
                    "Unexpected HEX address or overlapping record")
            require(offset + len(payload) <= 65536, "HEX record crosses a 64 KiB boundary")
            decoded.extend(payload)
        else:
            require(kind == 1 and offset == 0 and not payload, "Unexpected HEX record")
            eof = True
    require(eof and decoded == expected_image, "HEX/BIN readback mismatch")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    parser.add_argument("--version", required=True)
    parser.add_argument("--fpga-self-test", action="store_true")
    parser.add_argument("--spi2-slave-test", action="store_true")
    args = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    config = (root / "bootloader/TMS570LS31x/bl_config.h").read_text(encoding="utf-8")

    def constant(name):
        match = re.search(r"^#define\s+" + name + r"\s+(0x[0-9a-fA-F]+)U?\s*$", config, re.M)
        require(match is not None, f"Missing Flash layout constant: {name}")
        return int(match[1], 16)

    app_base, app_capacity = constant("APP_START_ADDRESS"), constant("APP_SIZE_BYTES")
    backup_base, backup_capacity = constant("ROLLBACK_START_ADDRESS"), constant("ROLLBACK_SIZE_BYTES")
    require(backup_base + backup_capacity <= app_base, "Rollback partition overlaps APP")
    elf = args.out.read_bytes()
    require(len(elf) >= 52 and elf[:6] == b"\x7fELF\x01\x02", "Expected big-endian ELF32")
    require(struct.unpack_from(">HH", elf, 16) == (2, 40), "Expected ARM executable")
    entry, phoff = struct.unpack_from(">II", elf, 24)
    stride, count = struct.unpack_from(">HH", elf, 42)
    require(stride == 32 and phoff + count * stride <= len(elf), "Invalid ELF program headers")
    load_bytes = {}
    for i in range(count):
        kind, offset, _, address, size, memory_size, _, _ = struct.unpack_from(
            ">8I", elf, phoff + i * stride)
        if kind != 1 or not size:
            continue
        require(size <= memory_size and offset + size <= len(elf), "Invalid ELF load segment")
        require(app_base <= address and address + size <= app_base + app_capacity,
                f"Unexpected load segment at 0x{address:08X}")
        for j, value in enumerate(elf[offset:offset + size]):
            require(address + j not in load_bytes or load_bytes[address + j] == value,
                    "Conflicting ELF load segments")
            load_bytes[address + j] = value
    require(load_bytes and min(load_bytes) == app_base, "Missing APP entry at APP base")
    image_size = max(load_bytes) - app_base + 1
    require(app_base <= entry < app_base + image_size, "Invalid APP execution entry")
    require(image_size <= backup_capacity, "Image exceeds rollback partition capacity")
    # Preserve all PT_LOAD content, including linker alignment bytes; erased gaps are FF.
    image = bytes(load_bytes.get(app_base + i, 255) for i in range(image_size))
    hex_path, bin_path = args.out.with_suffix(".hex"), args.out.with_suffix(".bin")
    lines, upper = [], None
    offset = 0
    while offset < image_size:
        address = backup_base + offset
        if upper != address >> 16:
            upper = address >> 16
            lines.append(record(4, 0, upper.to_bytes(2, "big")))
        length = min(16, image_size - offset, 65536 - (address & 65535))
        lines.append(record(0, address & 65535, image[offset:offset + length]))
        offset += length
    lines.append(record(1, 0, b""))
    bin_path.write_bytes(image)
    hex_path.write_text("\n".join(lines) + "\n", encoding="ascii")
    require(bin_path.read_bytes() == image, "BIN readback mismatch")
    verify_hex(hex_path, backup_base, image)
    report = {
        "version": args.version,
        "storage_address": f"0x{backup_base:08X}",
        "storage_last_address": f"0x{backup_base + image_size - 1:08X}",
        "execution_address": f"0x{app_base:08X}",
        "image_bytes": image_size,
        "crc32": f"0x{zlib.crc32(image):08X}",
        "fpga_self_test": args.fpga_self_test,
        "spi2_slave_test": args.spi2_slave_test,
        "files": {p.name: {"bytes": p.stat().st_size,
                           "sha256": hashlib.sha256(p.read_bytes()).hexdigest()}
                  for p in (args.out, hex_path, bin_path)},
        "validation": "HEX checksum/address/readback passed; all ELF load bytes preserved",
        "boot_metadata": "Not included. Legacy Bootloader requires matching rollback size/CRC in Bank7 Sector0.",
    }
    args.out.with_suffix(".json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    print(f"Rollback HEX: {hex_path}\nRollback BIN: {bin_path}")


if __name__ == "__main__":
    main()
