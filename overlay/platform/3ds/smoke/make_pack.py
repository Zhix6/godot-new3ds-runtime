"""Build a plain Godot PCK for the original PICA200 smoke-test scene."""

import argparse
import base64
import hashlib
from pathlib import Path
import struct
import zlib


def texture_png():
    def chunk(kind, payload):
        return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload))

    width = height = 64
    quadrants = [(235, 82, 65), (250, 210, 67), (55, 157, 231), (68, 213, 119)]
    pixels = bytearray()
    for y in range(height):
        pixels.append(0)
        for x in range(width):
            rgb = quadrants[(x // 32) + 2 * (y // 32)]
            scale = 0.45 if ((x // 8) ^ (y // 8)) & 1 else 1
            pixels.extend(int(channel * scale) for channel in rgb)
    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(pixels)) + chunk(b"IEND", b"")


def ctex(fmt, width, height, payload):
    header = struct.pack("<4s8I", b"GST2", 1, width, height, 0, 0, 0, 0, 0)
    image = struct.pack("<IHHIII", fmt, width, height, 0, 4, len(payload))
    return header + image + payload


def build_pack(version):
    source = Path(__file__).resolve().parent
    payload = bytearray()
    files = {name: (source / name).read_bytes() for name in ("project.godot", "main.tscn", "main.gd")}
    webp = base64.b64decode("UklGRiQAAABXRUJQVlA4TBcAAAAvB8ABAA/wJakzrT/IdP5jCQMf0f+ABwA=")
    files["png-test.ctex"] = ctex(1, 64, 64, b"PNG " + texture_png())
    files["webp-test.ctex"] = ctex(2, 8, 8, webp)
    files[".godot/global_script_class_cache.cfg"] = b"list=[]\n"
    directory = bytearray(struct.pack("<I", len(files)))
    for name, content in files.items():
        path = f"res://{name}".encode()
        path += bytes(-len(path) % 4)
        directory += struct.pack("<I", len(path)) + path
        directory += struct.pack("<QQ", len(payload), len(content))
        directory += hashlib.md5(content, usedforsecurity=False).digest() + bytes(4)
        payload += content
        payload += bytes(-len(payload) % 32)

    header = struct.pack("<4sIIIII", b"GDPC", version, 4, 7, 1, 0)
    if version == 2:
        data_start = 96 + len(directory)
        padding = bytes(-data_start % 32)
        return header + struct.pack("<Q", data_start + len(padding)) + bytes(64) + directory + padding + payload
    data_start = 96
    directory_start = data_start + len(payload)
    return header + struct.pack("<QQ", data_start, directory_start) + bytes(data_start - 40) + payload + directory


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--format", type=int, choices=(2, 3, 4), default=4)
    args = parser.parse_args()
    args.output.write_bytes(build_pack(args.format))
