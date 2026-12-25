"""Read metadata from an unencrypted Godot v4-format PCK directory."""
import argparse
import collections
import json
import struct
from pathlib import Path


def audit(path):
    with path.open("rb") as stream:
        def read(fmt):
            size = struct.calcsize(fmt)
            data = stream.read(size)
            if len(data) != size:
                raise ValueError("PCK truncado")
            return struct.unpack(fmt, data)

        magic, version, major, minor, patch, flags = read("<4s5I")
        if magic != b"GDPC" or version != 4:
            raise ValueError("Esperado PCK formato 4")
        if flags & 1:
            raise ValueError("Diretório criptografado")
        _, directory = read("<QQ")
        stream.seek(directory)
        count, = read("<I")
        if count > 2_000_000:
            raise ValueError("Diretório inválido")
        extensions = collections.Counter()
        for _ in range(count):
            length, = read("<I")
            if length > 65536:
                raise ValueError("Caminho inválido")
            name = stream.read(length).rstrip(b"\0").decode("utf-8")
            read("<QQ16sI")
            extensions[Path(name).suffix.lower() or "(sem extensão)"] += 1
        return {"engine": f"Godot {major}.{minor}.{patch}", "format": version,
                "entries": count, "extensions": dict(extensions.most_common())}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("pack", type=Path)
    print(json.dumps(audit(parser.parse_args().pack), indent=2))
