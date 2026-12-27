"""Build the isolated menu test without embedding any game files."""
import hashlib
import struct
import sys
from pathlib import Path

base = Path(__file__).resolve().parent
files = {p.name: p.read_bytes() for p in base.iterdir() if p.suffix in (".gd", ".tscn", ".godot")}
if len(sys.argv) > 2:
    # The offline test removes just the two external social buttons.
    # Resolve from the user's local export and never store game files in Git.
    name = "arena_advanced/telas_lyran.gd"
    with Path(sys.argv[2]).open("rb") as game:
        magic, fmt, flags, start, offset = struct.unpack("<4sI12xIQQ", game.read(40))
        if magic != b"GDPC" or fmt not in (3, 4) or flags & 5:
            raise ValueError("Expected a standalone PCK with a readable directory")
        game.seek(offset)
        count, = struct.unpack("<I", game.read(4))
        for _ in range(count):
            length, = struct.unpack("<I", game.read(4))
            if length > 65536:
                raise ValueError("Bad path length")
            path = game.read(length).rstrip(b"\0").decode()
            pos, size, attr = struct.unpack("<QQ16xI", game.read(36))
            if path.removeprefix("res://") == name:
                if attr or size > 1024 * 1024:
                    raise ValueError("Unsupported HUD format")
                game.seek(start + pos)
                source = game.read(size).decode()
                lines = source.splitlines(keepends=True)
                buttons = [line for line in lines if line.strip().startswith(('h.add_child(_botao("Discord"', 'h.add_child(_botao("YouTube"'))]
                if len(buttons) != 2:
                    raise ValueError("HUD changed, review offline integration")
                files[name] = "".join(line for line in lines if line not in buttons).encode()
                break
        else:
            raise ValueError("Missing HUD script")
sky = Path(sys.argv[1]).with_name("menu_sky.png")
if sky.exists():
    files[sky.name] = sky.read_bytes()
classes = {
    "UiKit": ("RefCounted", "scripts/ui/kit/ui_kit.gd"),
    "PkMenuList": ("VBoxContainer", "scripts/ui/kit/pk_menu_list.gd"),
    "PkWindow": ("PanelContainer", "scripts/ui/kit/pk_window.gd"),
    "GameState": ("RefCounted", "menu_state.gd"),
    "Controls": ("RefCounted", "menu_controls.gd"),
}
entries = ['{"base": &"%s", "class": &"%s", "is_tool": false, "is_abstract": false, "icon": "", "language": &"GDScript", "path": "res://%s"}' % (parent, name, path)
           for name, (parent, path) in classes.items()]
files[".godot/global_script_class_cache.cfg"] = ("list=[" + ",\n".join(entries) + "]\n").encode()
directory = bytearray(struct.pack("<I", len(files)))
data = bytearray()
for name, content in files.items():
    path = name.encode()
    path += bytes(-len(path) % 4)
    directory += struct.pack("<I", len(path)) + path
    directory += struct.pack("<QQ", len(data), len(content)) + hashlib.md5(content, usedforsecurity=False).digest() + bytes(4)
    data += content
    data += bytes(-len(data) % 32)
header = struct.pack("<4sIIIIIQQ", b"GDPC", 4, 4, 7, 1, 0, 96, 96+len(data))
out = Path(sys.argv[1])
if out.name != "Menu.pck":
    raise ValueError("Expected separate Menu.pck")
out.write_bytes(header + bytes(56) + data + directory)
