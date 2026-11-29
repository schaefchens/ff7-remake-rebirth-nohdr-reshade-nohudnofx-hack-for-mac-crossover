#!/usr/bin/env python3
"""Run an isolated CrossOver test without touching the installed game."""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bottle", required=True)
    parser.add_argument("--game", choices=("rebirth", "remake"), default="rebirth")
    parser.add_argument("--crossover", type=Path, default=Path.home() / "Applications/CrossOver.app")
    args = parser.parse_args()
    wine = args.crossover / "Contents/SharedSupport/CrossOver/bin/wine"
    if not wine.is_file():
        parser.error("Use --crossover with your CrossOver.app path")
    with tempfile.TemporaryDirectory(prefix="ff7-nohdr-", dir="/private/tmp") as temporary:
        work = Path(temporary)
        (work / "FFVIIHook").mkdir()
        definition = work / "original.def"
        definition.write_text("LIBRARY xinput1_3.dll\nEXPORTS\n XInputGetState @2\n XInputSetState @3\n")
        subprocess.run(["x86_64-w64-mingw32-gcc", "-shared", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-o", str(work / "FFVIIHook/xinput1_3.dll"), str(ROOT / "tests/smoke_original.c"), str(definition)], check=True)
        subprocess.run([sys.executable, str(ROOT / "build.py"), "--game", args.game,
                        "--ffviihook", str(work / "FFVIIHook/xinput1_3.dll"), "--output", str(work)], check=True)
        library = work / "xinput.a"
        subprocess.run(["x86_64-w64-mingw32-dlltool", "-d", str(definition), "-l", str(library)], check=True)
        executable = work / "smoke_test.exe"
        subprocess.run(["x86_64-w64-mingw32-gcc", "-O2", "-Wall", "-Wextra", "-Werror", "-static-libgcc",
                        "-o", str(executable), str(ROOT / "tests/smoke_test.c"), str(library),
                        "-ldxgi", "-ld3d12", "-ldxguid", "-luuid"], check=True)
        windows = "Z:" + str(executable).replace("/", "\\")
        result = subprocess.run([str(wine), "--bottle", args.bottle, "--no-update", "--debugmsg=-all",
                                 "--dll", "xinput1_3=n,b", "--env", f"{args.game.upper()}_HDR_LOG=Z:{work}/probe.log",
                                 "--cx-app", windows], cwd="/private/tmp", timeout=90)
        log = work / "probe.log"
        if log.exists():
            print(log.read_text())
        if result.returncode:
            raise SystemExit(result.returncode)
        print("PASS: XInput forwarding, SDR display reporting, and D3D12 device creation")


if __name__ == "__main__":
    main()
