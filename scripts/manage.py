#!/usr/bin/env python3
"""Install and restore the Rebirth HDR loader with verified local backups."""
import argparse
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from scripts.pe import export_layout

FILES = ("xinput1_3.dll", "FFVIIHook/xinput1_3.dll", "dinput8.dll")


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def atomic_copy(source, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary = tempfile.mkstemp(prefix=".nohdr-", dir=target.parent)
    os.close(descriptor)
    try:
        shutil.copy2(source, temporary)
        os.replace(temporary, target)
    finally:
        Path(temporary).unlink(missing_ok=True)


def save_state(path, data):
    temporary = path.with_suffix(".tmp")
    temporary.write_text(json.dumps(data, indent=2) + "\n")
    os.replace(temporary, path)


def ensure_closed():
    processes = subprocess.check_output(["ps", "-axo", "comm"], text=True)
    for command in processes.splitlines():
        if command.strip().lower().replace("\\", "/").rsplit("/", 1)[-1] in ("ff7rebirth.exe", "ff7rebirth_.exe"):
            raise ValueError("Close Rebirth before installing or restoring its DLLs.")


def normalize_game(path):
    game = Path(path).expanduser().resolve()
    if game.is_file():
        game = game.parent
    if (game / "End/Binaries/Win64/ff7rebirth_.exe").is_file():
        game /= "End/Binaries/Win64"
    if not (game / "ff7rebirth_.exe").is_file():
        raise ValueError("Select Rebirth's End/Binaries/Win64 folder containing ff7rebirth_.exe.")
    for name in (*FILES, ".ff7-nohdr", "FFVIIHook"):
        if (game / name).is_symlink():
            raise ValueError(f"Refusing to replace a symbolic link: {name}")
    return game


def discover_games():
    bottles = Path.home() / "Library/Application Support/CrossOver/Bottles"
    candidates = set()
    for bottle in bottles.glob("*"):
        steam = bottle / "drive_c/Program Files (x86)/Steam"
        libraries = [steam]
        for vdf in (steam / "steamapps/libraryfolders.vdf", steam / "config/libraryfolders.vdf"):
            if vdf.is_file():
                for raw in re.findall(r'"path"\s+"([^"\n]+)"', vdf.read_text(errors="replace")):
                    path = PureWindowsPath(raw.replace("\\\\", "\\"))
                    if path.drive:
                        drive = bottle / "dosdevices" / path.drive.lower()
                        libraries.append(drive.joinpath(*path.parts[1:]))
        for library in libraries:
            game = library / "steamapps/common/FINAL FANTASY VII REBIRTH/End/Binaries/Win64"
            if (game / "ff7rebirth_.exe").is_file():
                candidates.add(game.resolve())
    return sorted(candidates)


def choose_game(argument):
    if argument:
        return normalize_game(argument)
    games = discover_games()
    if len(games) == 1:
        return normalize_game(games[0])
    if not sys.stdin.isatty():
        raise ValueError("Pass --game with Rebirth's Win64 folder; a unique installation was not found.")
    if games:
        for index, path in enumerate(games, 1):
            print(f"{index}. {path}")
        choice = input("Choose a Rebirth installation number: ")
        try:
            index = int(choice) - 1
        except ValueError:
            raise ValueError("Enter one of the listed installation numbers.") from None
        if not 0 <= index < len(games):
            raise ValueError("Enter one of the listed installation numbers.")
        return normalize_game(games[index])
    return normalize_game(input("Paste the path to Rebirth's End/Binaries/Win64 folder: ").strip().strip("\"'"))


def install(game, release, disable_dinput8=False):
    ensure_closed()
    game = normalize_game(game)
    store = game / ".ff7-nohdr"
    state = store / "state.json"
    if state.exists():
        raise ValueError("A NoHDR installation is recorded. Restore it before reinstalling.")
    if any((game / name).exists() for name in ("dxgi.dll", "dxgi_orig.dll")):
        raise ValueError("A local DXGI proxy is present. Remove it using its own uninstall procedure first.")
    original = game / "xinput1_3.dll"
    if not original.is_file() or b"FFVIIHook by emoose" not in original.read_bytes():
        raise ValueError("Install FFVIIHook for Rebirth first; its original xinput1_3.dll is required.")
    if (game / "FFVIIHook/xinput1_3.dll").exists():
        raise ValueError("FFVIIHook/xinput1_3.dll already exists; refusing to overwrite an unrecorded DLL chain.")
    if (game / "dinput8.dll").exists() and not disable_dinput8:
        raise ValueError("dinput8.dll is present. If it is your previous HDR patch, rerun with --disable-dinput8 to back it up and disable it.")
    release = Path(release).resolve()
    metadata = json.loads((release / "build-info.json").read_text())
    loader = release / "xinput1_3.dll"
    if (metadata.get("format_version"), metadata.get("game"), metadata.get("architecture")) != (1, "ff7rebirth", "x86_64"):
        raise ValueError("Unsupported loader build metadata")
    if sha(loader) != metadata["loader_sha256"]:
        raise ValueError("Loader checksum does not match build-info.json")
    expected = metadata["ffviihook_exports"]
    if export_layout(original) != expected or export_layout(loader) != expected:
        raise ValueError("FFVIIHook exports differ from this loader. Rebuild with --ffviihook using your original DLL.")
    backup_name = "backups/" + datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    backup = store / backup_name
    backup.mkdir(parents=True)
    info = {"format_version": 1, "game": str(game), "backup": backup_name,
            "phase": "installing", "files": {}, "installed": {
                "xinput1_3.dll": sha(loader), "FFVIIHook/xinput1_3.dll": sha(original), "dinput8.dll": None}}
    for name in FILES:
        path = game / name
        info["files"][name] = {"sha256": sha(path) if path.exists() else None}
        if path.exists():
            atomic_copy(path, backup / name)
    save_state(state, info)
    try:
        atomic_copy(original, game / "FFVIIHook/xinput1_3.dll")
        atomic_copy(loader, original)
        (game / "dinput8.dll").unlink(missing_ok=True)
        info["phase"] = "installed"
        save_state(state, info)
    except BaseException:
        restore_originals(game, backup, info)
        state.unlink()
        raise
    print("Installed NoHDR. The original FFVIIHook is preserved in FFVIIHook/xinput1_3.dll.")
    print(f"Backups: {backup}")
    print("Set CrossOver's xinput1_3 DLL override to native,builtin, then launch normally through Steam.")
    return info


def restore_originals(game, backup, info):
    for name in FILES:
        expected = info["files"][name]["sha256"]
        if expected is not None and sha(backup / name) != expected:
            raise ValueError(f"Backup checksum failed for {name}; no restoration performed.")
    for name in FILES:
        if info["files"][name]["sha256"] is None:
            (game / name).unlink(missing_ok=True)
        else:
            atomic_copy(backup / name, game / name)


def restore(game):
    ensure_closed()
    game = normalize_game(game)
    store = game / ".ff7-nohdr"
    state = store / "state.json"
    info = json.loads(state.read_text())
    if info.get("format_version") != 1 or info.get("game") != str(game) or set(info.get("files", {})) != set(FILES):
        raise ValueError("Unsupported or mismatched installation record")
    backup = (store / info["backup"]).resolve()
    if not backup.is_relative_to(store.resolve()):
        raise ValueError("Backup path is outside the NoHDR directory")
    for name in FILES:
        path = game / name
        if path.exists():
            acceptable = {info["installed"][name]}
            if info["phase"] == "installing":
                acceptable.add(info["files"][name]["sha256"])
            if sha(path) not in acceptable:
                raise ValueError(f"{name} has changed since installation. Move that modified file aside before restoring.")
    restore_originals(game, backup, info)
    state.rename(backup / "restored-state.json")
    print("Restored the previous DLLs. Backups have been retained.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("install", "restore", "status"))
    parser.add_argument("--game", type=Path, help="Rebirth game root or End/Binaries/Win64 folder")
    parser.add_argument("--release", type=Path, default=ROOT / "release")
    parser.add_argument("--disable-dinput8", action="store_true", help="Back up and disable an existing dinput8 HDR patch")
    args = parser.parse_args()
    try:
        game = choose_game(args.game)
        if args.action == "install":
            install(game, args.release, args.disable_dinput8)
        elif args.action == "restore":
            restore(game)
        else:
            print(game)
            print("NoHDR installation recorded" if (game / ".ff7-nohdr/state.json").exists() else "No NoHDR installation recorded")
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Error: {error}\n")


if __name__ == "__main__":
    main()
