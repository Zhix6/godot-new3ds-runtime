"""Compare eager and sequential GDSC 101 record decoding in a local PCK.

Reads a standalone, unencrypted Godot 4 PCK in place. No game code executes.
Requires libzstd when the export contains compressed GDScript buffers.
"""

import argparse
import ctypes as ct
from ctypes.util import find_library
from functools import cache
import mmap
from pathlib import Path
from struct import unpack_from


def require(ok, message):
    if not ok:
        raise ValueError(message)


@cache
def zstd():
    lib = ct.CDLL(find_library("zstd") or "libzstd.so.1")
    lib.ZSTD_decompress.argtypes = [ct.c_void_p, ct.c_size_t, ct.c_void_p, ct.c_size_t]
    lib.ZSTD_decompress.restype = ct.c_size_t
    return lib


def scripts(pack):
    magic, fmt, flags, base, directory = unpack_from("<4sI12xIQQ", pack)
    require(magic == b"GDPC" and fmt in (3, 4) and not flags & 5, "unsupported PCK")
    count, = unpack_from("<I", pack, directory)
    pos = directory + 4
    for _ in range(count):
        length, = unpack_from("<I", pack, pos)
        pos += 4 + length
        path = pack[pos-length:pos].rstrip(b"\0")
        offset, size, attr = unpack_from("<QQ16xI", pack, pos)
        pos += 36
        if path.endswith(b".gdc"):
            require(not attr and base + offset + size <= len(pack), "unsupported GDC entry")
            yield pack[base+offset:base+offset+size]


def skip_literal(data, pos):
    tag, = unpack_from("<I", data, pos)
    kind = tag & 255
    pos += 4
    if kind == 0:
        return pos
    if kind in (1, 2, 3):
        return pos + (8 if tag & 65536 else 4)
    if kind in (4, 21):
        strings = 1
    elif kind == 22:
        names, subs, flags = unpack_from("<III", data, pos)
        require(names & (1 << 31), "legacy NodePath")
        pos += 12
        strings = (names & 0x7fffffff) + subs + bool(flags & 2)
    else:
        raise ValueError(f"unsupported literal type {kind}")
    for _ in range(strings):
        length, = unpack_from("<I", data, pos)
        pos += 4 + ((length + 3) & ~3)
    return pos


def validate(raw):
    magic, ver, expanded = unpack_from("<4sII", raw)
    require(magic == b"GDSC" and ver == 101, "unsupported tokenizer")
    data, pos = raw, 12
    if expanded:
        require(expanded <= 128 * 1024 * 1024, "oversized test buffer")
        data = ct.create_string_buffer(expanded)
        pos = 0
        require(zstd().ZSTD_decompress(data, expanded, raw[12:], len(raw)-12) == expanded,
                "zstd size mismatch")
        data = data.raw
    names, literals, lines, count = unpack_from("<IIII", data, pos)
    pos += 16
    require(pos + 4*(names+literals) + 16*lines + 5*count <= len(data), "invalid sizes")
    for _ in range(names):
        length, = unpack_from("<I", data, pos)
        pos += 4 + 4*length
    for _ in range(literals):
        pos = skip_literal(data, pos)
    pos += 16*lines
    start = pos
    expected = []
    for _ in range(count):
        tag, = unpack_from("<I", data, pos)
        pos += 4 if tag & 128 else 1
        line, = unpack_from("<I", data, pos)
        kind = tag & 127
        index = tag >> 8 if kind in (1, 2, 3, 98) else None
        if index is not None:
            require(index < (names if kind in (1, 2) else literals), "invalid lookup")
        expected.append((kind, index, line))
        pos += 4
    require(pos == len(data), "unexpected trailing bytes")
    pos = start
    for item in expected:
        require(pos + 5 <= len(data), "short record")
        end = pos + (8 if data[pos] & 128 else 5)
        kind = data[pos] & 127
        require(end <= len(data) and kind < 100, "invalid record")
        index = int.from_bytes(data[pos+1:end-4], "little") if kind in (1, 2, 3, 98) else None
        line = int.from_bytes(data[end-4:end], "little")
        require((kind, index, line) == item, "stream mismatch")
        pos = end
    require(pos == len(data), "stream length mismatch")
    return count, bool(expanded)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pck", type=Path)
    args = parser.parse_args()
    files = compressed = total = largest = 0
    with args.pck.open("rb") as file, mmap.mmap(file.fileno(), 0, access=mmap.ACCESS_READ) as pack:
        for raw in scripts(pack):
            count, packed = validate(raw)
            files += 1
            compressed += packed
            total += count
            largest = max(largest, count)
    require(files > 0, "no GDScript binaries")
    print(f"PASS: {files} GDC, {compressed} zstd, {total} records, max {largest} per file")


if __name__ == "__main__":
    main()
