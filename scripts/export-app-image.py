"""Export an APP ELF to matching HEX/BIN; preserve all load bytes and verify output."""
import argparse
import hashlib
from importlib import import_module
import json
from pathlib import Path
import struct
import zlib

# Use the existing Intel HEX writer/checker; APP addresses stay unrelocated.
hex_helpers = import_module("export-rollback-image")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    elf = args.out.read_bytes()
    require = hex_helpers.require
    require(len(elf) >= 52 and elf[:6] == b"\x7fELF\x01\x02", "Expected big-endian ELF32")
    require(struct.unpack_from(">HH", elf, 16) == (2, 40), "Expected ARM executable")
    entry, phoff = struct.unpack_from(">II", elf, 24)
    stride, count = struct.unpack_from(">HH", elf, 42)
    require(stride == 32 and phoff + count * stride <= len(elf), "Invalid program headers")
    load = {}
    for i in range(count):
        kind, offset, _, address, size, memory_size, _, _ = struct.unpack_from(">8I", elf, phoff+i*stride)
        if kind != 1 or not size:
            continue
        require(size <= memory_size and offset+size <= len(elf), "Invalid load segment")
        require(0x180000 <= address and address+size <= 0x300000, "Load segment outside APP")
        for j, value in enumerate(elf[offset:offset+size]):
            require(address+j not in load or load[address+j] == value, "Conflicting load segments")
            load[address+j] = value
    require(load and min(load) == 0x180000, "Missing APP entry bytes")
    base, end = min(load), max(load)+1
    require(base <= entry < end, "Invalid execution entry")
    image = bytes(load.get(address, 255) for address in range(base, end))
    bin_path, hex_path = args.out.with_suffix(".bin"), args.out.with_suffix(".hex")
    lines, upper = [], None
    for offset in range(0, len(image), 16):
        address = base+offset
        if upper != address >> 16:
            upper = address >> 16
            lines.append(hex_helpers.record(4, 0, upper.to_bytes(2, "big")))
        lines.append(hex_helpers.record(0, address & 65535, image[offset:offset+16]))
    lines.append(hex_helpers.record(1, 0, b""))
    bin_path.write_bytes(image)
    hex_path.write_text("\n".join(lines)+"\n", encoding="ascii")
    require(bin_path.read_bytes() == image, "BIN readback mismatch")
    hex_helpers.verify_hex(hex_path, base, image)
    manifest = dict(
        base=f"0x{base:08X}", last_address=f"0x{end-1:08X}", entry=f"0x{entry:08X}",
        image_bytes=len(image), crc32=f"0x{zlib.crc32(image):08X}",
        validation="HEX/BIN readback passed; every ELF load byte preserved; gaps FF",
        boot_metadata="Not included; legacy Bootloader requires matching APP size/CRC in Bank7 Sector0",
        files={path.name: dict(bytes=path.stat().st_size,
                              sha256=hashlib.sha256(path.read_bytes()).hexdigest())
               for path in (args.out, hex_path, bin_path)})
    args.out.with_suffix(".json").write_text(json.dumps(manifest, indent=2)+"\n", encoding="utf-8")
    print(json.dumps(manifest, indent=2))


if __name__ == "__main__":
    main()
