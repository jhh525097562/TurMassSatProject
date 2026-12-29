"""Independent CRC/replica check of a 64 KiB Bank7 DSS binary snapshot."""
import argparse
import json
import struct
import zlib
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bank7', type=Path)
    boot_mode = parser.add_mutually_exclusive_group()
    boot_mode.add_argument('--confirmed-slot', type=int, choices=(1, 2),
                           help='Also require a normal boot and confirmed request for this slot')
    boot_mode.add_argument('--trial-slot', type=int, choices=(1, 2),
                           help='Also require a CRC-valid trial boot and pending request for this slot')
    args = parser.parse_args()
    raw = args.bank7.read_bytes()
    if len(raw) != 65536:
        raise ValueError('Expected all four Bank7 sectors (65536 bytes)')
    latest = []
    for base in (0x8000, 0xC000):
        valid = []
        for offset in range(base, base + 16384, 256):
            r = raw[offset:offset + 256]
            if r[:4] != b'MYP4' or struct.unpack_from('>6H', r, 4) != (4, 32, 256, 102, 1, 0):
                continue
            crc, inv = struct.unpack_from('>II', r, 240)
            commit, complement = struct.unpack_from('>II', r, 248)
            if zlib.crc32(r[:240]) != crc or inv != (crc ^ 0xFFFFFFFF):
                continue
            if commit != 0x434F4D54 or complement != (commit ^ 0xFFFFFFFF):
                continue
            sequence = struct.unpack_from('>Q', r, 16)[0]
            valid.append((sequence, r))
        if not valid:
            raise ValueError('No valid V4 record in sector at ' + hex(base))
        seq, record = max(valid, key=lambda item: item[0])
        latest.append((seq, record))
        print(json.dumps(dict(sector=hex(0xF0200000 + base), valid=len(valid),
                              sequence=seq, rate=record[33], dc_mask=record[41],
                              frequency=struct.unpack_from('>I', record, 36)[0])))
    if latest[0] != latest[1]:
        raise ValueError('Replicas differ')
    print('PARAM_SNAPSHOT_PASS CRC32=independent_zlib identical_bytes=256')
    if args.confirmed_slot or args.trial_slot:
        decoded = []
        for base, length in ((0, 16), (0x4000, 32)):
            records = []
            for offset in range(base, base + 16384, 128):
                r = raw[offset:offset + 128]
                if r[:4] != b'MYRE' or struct.unpack_from('>HH', r, 4) != (1, length):
                    continue
                crc = struct.unpack_from('>I', r, 12 + length)[0]
                if zlib.crc32(r[:12 + length]) != crc:
                    continue
                records.append((struct.unpack_from('>I', r, 8)[0], r[12:12 + length]))
            if not records:
                raise ValueError('Missing boot record at ' + hex(base))
            sequence, payload = max(records, key=lambda item: item[0])
            print(json.dumps(dict(boot_sector=hex(base), sequence=sequence, payload=payload.hex())))
            decoded.append(payload)
        report, request = decoded
        slot = args.confirmed_slot or args.trial_slot
        action = 1 if args.confirmed_slot else 2
        if report[1] != slot or report[2] != action or struct.unpack_from('>H', report, 6)[0] != 1:
            raise ValueError('Boot report does not match the requested slot/action/valid image CRC')
        if args.confirmed_slot:
            if request[0] != 4 or request[1] != slot or request[2] != slot or request[5] != 1:
                raise ValueError('Upgrade request is not confirmed for the requested slot')
            print('BOOT_CONFIRMED_PASS slot=' + str(slot))
        else:
            if request[0] != 3 or request[3] != slot or request[5] != 0:
                raise ValueError('Upgrade request is not an unconfirmed trial for the requested slot')
            print('BOOT_TRIAL_PASS slot=' + str(slot))


if __name__ == '__main__':
    main()
