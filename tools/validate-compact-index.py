"""Test the patched CompactIndex C++ methods on an unencrypted local PCK.

Uses a host deque instead of Godot's page allocator. No game assets are written
out. This verifies the actual lookup/erase code, not the console's heap usage.
"""
import argparse
import hashlib
import struct
import subprocess
import tempfile
from pathlib import Path

PRELUDE = r"""
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>
using String = std::string;
struct PackedSourcePCK {};
struct PathMD5 { uint64_t a, b; };
struct PackedFile {
    String pack;
    PackedSourcePCK *src;
    uint64_t offset, size;
    uint8_t md5[16];
    bool encrypted, bundle, delta;
    struct { bool is_empty() const { return true; } } salt;
};
template <class T> struct PagedArrayPool { explicit PagedArrayPool(unsigned) {} };
template <class T> struct PagedArray : std::deque<T> {
    void set_page_pool(PagedArrayPool<T> *) {}
};
struct PackedData { struct CompactIndex; };
"""
TEST = r"""
int main() {
    PackedSourcePCK src;
    PackedData::CompactIndex index("test", &src);
    PackedFile file{};
    file.pack = "test";
    file.src = &src;
    struct Record { PathMD5 key; uint64_t off, len; uint8_t md5[16]; };
    static_assert(sizeof(Record) == 48);
    Record row;
    std::vector<Record> rows;
    while (fread(&row, sizeof(row), 1, stdin)) {
        file.offset = row.off;
        file.size = row.len;
        memcpy(file.md5, row.md5, 16);
        assert(index.accepts(file));
        assert(!index.find(row.key));
        index.insert(row.key, file);
        rows.push_back(row);
    }
    assert(!rows.empty() && feof(stdin));
    auto check = [&](const Record &r) {
        auto *entry = index.find(r.key);
        assert(entry && entry->size == r.len && entry->offset == r.off);
        assert(!memcmp(r.md5, entry->md5, 16));
    };
    for (const auto &r : rows) check(r);
    for (size_t i = 0; i < rows.size(); i += 3) {
        index.erase(rows[i].key);
        assert(!index.find(rows[i].key));
    }
    for (size_t i = 0; i < rows.size(); i += 3) {
        auto &r = rows[i];
        file.offset = r.off = 42;
        file.size = r.len;
        memcpy(file.md5, r.md5, 16);
        index.insert(r.key, file);
    }
    for (const auto &r : rows) check(r);
    assert(index.entries.size() == rows.size());
    file.offset = UINT64_C(1) << 32;
    assert(!index.accepts(file));
    file.offset = 42;
    file.encrypted = true;
    assert(!index.accepts(file));
    printf("PASS: %zu records, lookup, erase, reuse, fallback\n", rows.size());
}
"""


def records(pack):
    magic, fmt, flags, base, directory = struct.unpack("<4sI12xIQQ", pack.read(40))
    if magic != b"GDPC" or fmt not in (3, 4) or flags & 5:
        raise ValueError("Expected a regular PCK v3 or v4")
    pack.seek(directory)
    count, = struct.unpack("<I", pack.read(4))
    for _ in range(count):
        size, = struct.unpack("<I", pack.read(4))
        if size > 1024 * 1024:
            raise ValueError("Invalid name size")
        path = pack.read(size).rstrip(b"\x00").removeprefix(b"res://")
        offset, length, digest, attr = struct.unpack("<QQ16sI", pack.read(36))
        if attr:
            raise ValueError("This test expects ordinary entries")
        key = hashlib.md5(path, usedforsecurity=False).digest()
        yield struct.pack("<16sQQ16s", key, base + offset, length, digest)


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("engine", type=Path)
    args.add_argument("pck", type=Path)
    options = args.parse_args()
    source = (options.engine / "core/io/file_access_pack.cpp").read_text()
    start = source.index("struct PackedData::CompactIndex {")
    end = source.index("\n};", start) + 3
    with tempfile.TemporaryDirectory() as temp:
        exe = Path(temp) / "check"
        subprocess.run(["g++", "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-x", "c++", "-", "-o", exe], check=True, text=True,
                       input=PRELUDE + source[start:end] + TEST)
        with options.pck.open("rb") as pack:
            subprocess.run([exe], check=True, input=b"".join(records(pack)))


if __name__ == "__main__":
    main()
