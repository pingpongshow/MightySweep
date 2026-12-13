#!/usr/bin/env python3
"""Packs the simulator's uncompressed 8-bit RGB pictures: shrink_png.py FILE..."""
import struct
import sys
import zlib


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


for path in sys.argv[1:]:
    raw = open(path, "rb").read()
    at, head, body = 8, b"", b""
    while at < len(raw):
        size, kind = struct.unpack(">I4s", raw[at:at + 8])
        if kind == b"IHDR":
            head = raw[at + 8:at + 8 + size]
        if kind == b"IDAT":
            body += raw[at + 8:at + 8 + size]
        at += size + 12
    with open(path, "wb") as f:
        f.write(raw[:8] + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(zlib.decompress(body), 9)) + chunk(b"IEND", b""))
