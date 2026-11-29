#!/usr/bin/env python3
"""Build the x86-64 loader; FFVIIHook itself is never bundled."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from scripts.pe import export_layout, exports
from scripts.profiles import GAMES, compatibility

ROOT = Path(__file__).resolve().parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", choices=GAMES, default="rebirth", help="Game-specific compatibility path")
    parser.add_argument("--ffviihook", type=Path, help="Build against this original FFVIIHook's exports")
    parser.add_argument("--output", type=Path, help="Defaults to release/<game>")
    parser.add_argument("--prefix", default="x86_64-w64-mingw32-", help="MinGW tool prefix")
    args = parser.parse_args()
    cc, dlltool = args.prefix + "gcc", args.prefix + "dlltool"
    for tool in (cc, dlltool):
        if not shutil.which(tool):
            parser.error(f"Missing {tool}. On macOS: brew install mingw-w64")
    layout = export_layout(args.ffviihook) if args.ffviihook else json.loads((ROOT / "src/ffviihook_exports.json").read_text())
    layout = sorted(layout, key=lambda item: item["ordinal"])
    if len({item["ordinal"] for item in layout}) != len(layout):
        parser.error("Duplicate export ordinals")
    if len({item["name"] for item in layout}) != len(layout):
        parser.error("Duplicate export names")
    for item in layout:
        if not item["name"] or not re.fullmatch(r"[A-Za-z_?@$][A-Za-z0-9_?@$]*", item["name"]):
            parser.error("Unnamed or unsupported exports require a separate loader implementation")
    if not {(2, "XInputGetState"), (3, "XInputSetState")} <= {(item["ordinal"], item["name"]) for item in layout}:
        parser.error("Expected XInputGetState @2 and XInputSetState @3")
    output = (args.output or ROOT / "release" / args.game).resolve()
    output.mkdir(parents=True, exist_ok=True)
    (ROOT / "build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="loader-", dir=ROOT / "build") as temporary:
        work = Path(temporary)
        lines = ["LIBRARY xinput1_3.dll", "EXPORTS"]
        for item in layout:
            name, ordinal = item["name"], item["ordinal"]
            target = "proxy_" + name if name in ("XInputGetState", "XInputSetState") else f'"FFVIIHook/xinput1_3.{name}"'
            lines.append(f"    {name}={target} @{ordinal}")
        definition = work / "loader.def"
        definition.write_text("\n".join(lines) + "\n")
        original = work / "original.def"
        original.write_text("LIBRARY ffviihook_import_placeholder.dll\nEXPORTS\n    XInputGetState @2\n    XInputSetState @3\n")
        library = work / "original.a"
        subprocess.run([dlltool, "-d", str(original), "-l", str(library)], check=True)
        # dlltool strips directories. Pad the COFF name in place to preserve
        # the original mod's filename while loading it from a separate folder.
        data = library.read_bytes()
        placeholder = b"ffviihook_import_placeholder.dll\0"
        relative = b"FFVIIHook/xinput1_3.dll\0"
        if data.count(placeholder) != 1:
            raise RuntimeError("Unexpected MinGW import library layout")
        library.write_bytes(data.replace(placeholder, relative.ljust(len(placeholder), b"\0")))
        binary = work / "xinput1_3.dll"
        defines = ["-DFF7_REMAKE"] if args.game == "remake" else []
        subprocess.run([cc, *defines, "-shared", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-Wno-cast-function-type", "-Wno-misleading-indentation", "-static-libgcc",
                        "-Wl,--no-insert-timestamp", "-Wl,--strip-debug", "-o", str(binary),
                        str(ROOT / "src/hdrfix.c"), str(ROOT / "src/xinput_bridge.c"),
                        str(definition), str(library), "-ldxguid", "-luuid"], check=True)
        if export_layout(binary) != layout:
            raise RuntimeError("Built loader changed the original export names or ordinals")
        for item in exports(binary):
            if item["name"] not in ("XInputGetState", "XInputSetState") and item["forwarder"] != "FFVIIHook/xinput1_3." + item["name"]:
                raise RuntimeError("Incorrect FFVIIHook export forwarding")
        shutil.copy2(binary, output / binary.name)
    metadata = {"format_version": 2, "game": GAMES[args.game]["id"], "architecture": "x86_64",
                "loader_sha256": hashlib.sha256((output / "xinput1_3.dll").read_bytes()).hexdigest(),
                "ffviihook_exports": layout, "compatibility": compatibility(args.game)}
    (output / "build-info.json").write_text(json.dumps(metadata, indent=2) + "\n")
    print(f"Built {output / 'xinput1_3.dll'}; verified {len(layout)} export names, ordinals and forwarders")


if __name__ == "__main__":
    main()
