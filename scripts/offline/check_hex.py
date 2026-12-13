"""Strict offline Intel HEX inspection for a 62 KiB CodeFlash profile."""
import argparse
import hashlib
import json
import re
import stat
from pathlib import Path

MAIN = 0x08000000
CAPACITY = 62 * 1024
MAX_FILE = 2 * 1024 * 1024


def record(line):
    if not re.fullmatch(rb":[0-9a-fA-F]{10,520}", line) or len(line) % 2 != 1:
        raise ValueError("invalid HEX record syntax")
    raw = bytes.fromhex(line[1:].decode("ascii"))
    if raw[0] + 5 != len(raw):
        raise ValueError("byte count mismatch")
    if sum(raw) & 255:
        raise ValueError("checksum mismatch")
    return int.from_bytes(raw[1:3], "big"), raw[3], raw[4:-1]


def inspect(blob, *, zero_alias=False):
    if len(blob) > MAX_FILE:
        raise ValueError("file exceeds 2 MiB")
    base = 0 if zero_alias else MAIN
    upper = 0
    eof = False
    image = bytearray()
    for number, line in enumerate(blob.splitlines(), 1):
        try:
            if eof:
                raise ValueError("record after EOF")
            offset, kind, data = record(line)
            if kind == 4:
                if offset or len(data) != 2:
                    raise ValueError("invalid extended linear address")
                upper = int.from_bytes(data, "big") << 16
                if upper != base:
                    raise ValueError("unexpected address base")
            elif kind == 1:
                if offset or data:
                    raise ValueError("invalid EOF")
                eof = True
            elif kind == 0:
                if not data or offset + len(data) > 0x10000:
                    raise ValueError("empty data or address wrap")
                address = upper + offset
                if not base <= address < address + len(data) <= base + CAPACITY:
                    raise ValueError("outside selected CodeFlash range")
                if address != base + len(image):
                    raise ValueError("gap, overlap or out-of-order data")
                image.extend(data)
            else:
                raise ValueError(f"unsupported record type {kind:02X}")
        except ValueError as error:
            raise ValueError(f"line {number}: {error}") from error
    if not eof or not image:
        raise ValueError("missing EOF or no image")
    return {
        "profile": "assumed-zero-alias" if zero_alias else "physical-main",
        "start": hex(base), "end_exclusive": hex(base + len(image)),
        "bytes": len(image), "file_sha256": hashlib.sha256(blob).hexdigest(),
        "image_sha256": hashlib.sha256(image).hexdigest(),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("file", type=Path)
    parser.add_argument("--assume-zero-alias", action="store_true",
                        help="inspect zero-based input only, without proving BOOT mapping")
    args = parser.parse_args()
    try:
        if not stat.S_ISREG(args.file.lstat().st_mode):
            raise ValueError("expected a regular local file")
        with args.file.open("rb") as stream:
            result = inspect(stream.read(MAX_FILE + 1), zero_alias=args.assume_zero_alias)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print(json.dumps(result, sort_keys=True))


if __name__ == "__main__":
    main()
