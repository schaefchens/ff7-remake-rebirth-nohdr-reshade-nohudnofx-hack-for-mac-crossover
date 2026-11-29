#!/usr/bin/env python3
"""Install/restore the FF7 Remake/Rebirth CrossOver loader and optional user-supplied mods."""
import argparse
from datetime import datetime
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from scripts.configuration import reshade_hotkey, shader_hotkeys
from scripts.pe import export_layout
from scripts.profiles import GAMES, RESHADE_SHA256

FILES = ("xinput1_3.dll", "FFVIIHook/xinput1_3.dll", "dinput8.dll")
MOD_FILES = ("dxgi.dll", "ReShade64.dll", "ShaderToggler.addon64", "ShaderToggler.ini", "ReShade.ini")
ALLOWED_FILES = set(FILES + MOD_FILES)


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def atomic_copy(source, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary = tempfile.mkstemp(prefix=".nohdr-", dir=target.parent)
    try:
        with os.fdopen(descriptor, "wb") as stream:
            stream.write(source if isinstance(source, bytes) else Path(source).read_bytes())
        os.replace(temporary, target)
    finally:
        Path(temporary).unlink(missing_ok=True)


def save_state(path, data):
    atomic_copy((json.dumps(data, indent=2) + "\n").encode(), path)


def ensure_closed():
    processes = subprocess.check_output(["ps", "-axo", "comm"], text=True)
    for command in processes.splitlines():
        exe = command.strip().lower().replace("\\", "/").rsplit("/", 1)[-1]
        if exe in ("ff7rebirth.exe", "ff7rebirth_.exe", "ff7remake.exe", "ff7remake_.exe"):
            raise ValueError("Close Remake and Rebirth before installing or restoring mod files.")


def game_key(game):
    matches = [key for key, profile in GAMES.items() if (game / profile["exe"]).is_file()]
    if len(matches) != 1:
        raise ValueError("Select End/Binaries/Win64 containing ff7remake_.exe or ff7rebirth_.exe.")
    return matches[0]


def reject_symlinks(game):
    for name in (*ALLOWED_FILES, ".ff7-nohdr", ".ff7-nohdr/state.json", ".ff7-nohdr/backups", "FFVIIHook"):
        if (game / name).is_symlink():
            raise ValueError(f"Refusing to replace a symbolic link: {name}")
        if (game / name).exists() and name in ALLOWED_FILES and not (game / name).is_file():
            raise ValueError(f"Expected a file: {name}")


def normalize_game(path):
    game = Path(path).expanduser().resolve()
    if game.is_file():
        game = game.parent
    if any((game / "End/Binaries/Win64" / p["exe"]).is_file() for p in GAMES.values()):
        game /= "End/Binaries/Win64"
    game_key(game)
    reject_symlinks(game)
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
                        libraries.append((bottle / "dosdevices" / path.drive.lower()).joinpath(*path.parts[1:]))
        for library in libraries:
            for profile in GAMES.values():
                game = library / "steamapps/common" / profile["folder"] / "End/Binaries/Win64"
                if (game / profile["exe"]).is_file():
                    candidates.add(game.resolve())
    return sorted(candidates)


def choose_game(argument):
    if argument:
        return normalize_game(argument)
    games = discover_games()
    if len(games) == 1:
        return normalize_game(games[0])
    if not sys.stdin.isatty():
        raise ValueError("Pass --game with the Win64 folder; a unique installation was not found.")
    if games:
        for index, path in enumerate(games, 1):
            print(f"{index}. {path}")
        try:
            index = int(input("Choose an installation number: ")) - 1
        except ValueError:
            raise ValueError("Enter one of the listed installation numbers.") from None
        if not 0 <= index < len(games):
            raise ValueError("Enter one of the listed installation numbers.")
        return normalize_game(games[index])
    return normalize_game(input("Paste the path to End/Binaries/Win64: ").strip().strip("\"'"))


def release_for(release, key):
    release = Path(release).resolve()
    if not (release / "build-info.json").is_file():
        release /= key
    metadata = json.loads((release / "build-info.json").read_text())
    if metadata.get("format_version") not in (1, 2) or metadata.get("game") != GAMES[key]["id"] or metadata.get("architecture") != "x86_64":
        raise ValueError("Unsupported loader build metadata or loader for the wrong game")
    loader = release / "xinput1_3.dll"
    if sha(loader) != metadata["loader_sha256"]:
        raise ValueError("Loader checksum does not match build-info.json")
    if export_layout(loader) != metadata["ffviihook_exports"]:
        raise ValueError("Loader exports differ from its metadata")
    return loader, metadata


def mod_plan(game, source, key, keep_hotkeys):
    source = Path(source).expanduser().resolve()
    reshade = source / "ReShade64.dll"
    if not reshade.is_file():
        reshade = source / "dxgi.dll"
    addon, config = source / "ShaderToggler.addon64", source / "ShaderToggler.ini"
    for path in (reshade, addon, config):
        if not path.is_file():
            raise ValueError(f"Missing mod file: {path.name}. Point --mod-dir at the folder containing the three mod files.")
    if sha(reshade) != RESHADE_SHA256:
        raise ValueError("Unsupported ReShade DLL. This patch requires the exact ReShade 6.7.3.2148 build in docs/COMPATIBILITY.md.")
    if sha(addon) != GAMES[key]["addon_sha256"]:
        raise ValueError("ShaderToggler does not match the tested game profile. See docs/COMPATIBILITY.md for the supported SHA-256.")
    ini = game / "ReShade.ini"
    if not ini.is_file():
        ini = source / "ReShade.ini"
    if not ini.is_file():
        ini = ROOT / "profiles/ReShade.ini"
    return {"dxgi.dll": None, "ReShade64.dll": reshade.read_bytes(),
            "ShaderToggler.addon64": addon.read_bytes(),
            "ShaderToggler.ini": config.read_bytes() if keep_hotkeys else shader_hotkeys(config.read_bytes(), key),
            "ReShade.ini": ini.read_bytes() if keep_hotkeys else reshade_hotkey(ini.read_bytes())}


def install(game, release, disable_dinput8=False, with_reshade=False, mod_dir=None, keep_hotkeys=False, dry_run=False):
    ensure_closed()
    game = normalize_game(game)
    key = game_key(game)
    store, state = game / ".ff7-nohdr", game / ".ff7-nohdr/state.json"
    if state.exists():
        raise ValueError("A NoHDR installation is recorded. Restore it before reinstalling.")
    if (game / "dxgi_orig.dll").exists():
        raise ValueError("A DXGI proxy chain is present. Remove it with its own uninstall procedure first.")
    original = game / "xinput1_3.dll"
    if not original.is_file() or b"FFVIIHook by emoose" not in original.read_bytes():
        raise ValueError(f"Install the original FFVIIHook for {GAMES[key]['title']} first; its xinput1_3.dll is required.")
    if (game / "FFVIIHook/xinput1_3.dll").exists():
        raise ValueError("FFVIIHook/xinput1_3.dll already exists. An unrecorded/manual chain must be restored or updated by hand.")
    if (game / "dinput8.dll").exists() and not disable_dinput8:
        raise ValueError("dinput8.dll is present. If it is your previous HDR patch, rerun with --disable-dinput8 to back it up and disable it.")
    loader, metadata = release_for(release, key)
    if export_layout(original) != metadata["ffviihook_exports"]:
        raise ValueError("FFVIIHook exports differ from this loader. Rebuild with --ffviihook using your original DLL.")
    plan = {"xinput1_3.dll": loader, "FFVIIHook/xinput1_3.dll": original.read_bytes(), "dinput8.dll": None}
    if with_reshade or mod_dir:
        if metadata.get("format_version") != 2:
            raise ValueError("This older loader package does not support the ReShade installation mode.")
        if (game / "dxgi.dll").exists() and sha(game / "dxgi.dll") != RESHADE_SHA256:
            raise ValueError("A different DXGI proxy is present; refusing to replace it.")
        plan.update(mod_plan(game, mod_dir or game, key, keep_hotkeys))
    elif any((game / n).exists() for n in ("dxgi.dll", "ReShade64.dll", "ShaderToggler.addon64")):
        raise ValueError("A local DXGI proxy/ReShade mod is present. Use --with-reshade for the supported mod or remove it first.")
    if key == "rebirth" and (with_reshade or mod_dir):
        print("Experimental Rebirth ReShade mode: a delayed fatal error remains unresolved. See docs/KNOWN_ISSUES.md.")
    if dry_run:
        print(f"Validated {GAMES[key]['title']}; would manage: " + ", ".join(plan))
        return {"dry_run": True, "files": list(plan)}
    backup_name = "backups/" + datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    backup = store / backup_name
    backup.mkdir(parents=True)
    info = {"format_version": 2, "game": str(game), "game_id": GAMES[key]["id"], "backup": backup_name,
            "phase": "installing", "files": {}, "installed": {}}
    for name, source in plan.items():
        path = game / name
        info["files"][name] = {"sha256": sha(path) if path.exists() else None}
        info["installed"][name] = (hashlib.sha256(source).hexdigest() if isinstance(source, bytes) else sha(source)) if source is not None else None
        if path.exists():
            atomic_copy(path, backup / name)
    save_state(state, info)
    try:
        for name in ("FFVIIHook/xinput1_3.dll", *[n for n in plan if n != "FFVIIHook/xinput1_3.dll"]):
            source = plan[name]
            if source is None:
                (game / name).unlink(missing_ok=True)
            else:
                atomic_copy(source, game / name)
        info["phase"] = "installed"
        save_state(state, info)
    except BaseException:
        restore_originals(game, backup, info)
        state.unlink()
        raise
    print(f"Installed {GAMES[key]['title']} loader; original FFVIIHook preserved in FFVIIHook/xinput1_3.dll.")
    print(f"Backups: {backup}")
    print("Set CrossOver's xinput1_3 DLL override to native,builtin, then launch normally through Steam.")
    return info


def validate_backups(backup, info):
    for name, entry in info["files"].items():
        path, expected = backup / name, entry["sha256"]
        if not path.resolve().is_relative_to(backup.resolve()) or path.is_symlink() or (expected is not None and (not path.is_file() or sha(path) != expected)):
            raise ValueError(f"Backup checksum failed for {name}; no restoration performed.")


def restore_originals(game, backup, info):
    validate_backups(backup, info)
    for name, entry in info["files"].items():
        if entry["sha256"] is None:
            (game / name).unlink(missing_ok=True)
        else:
            atomic_copy(backup / name, game / name)


def restore(game):
    ensure_closed()
    game = normalize_game(game)
    store, state = game / ".ff7-nohdr", game / ".ff7-nohdr/state.json"
    info = json.loads(state.read_text())
    names = set(info.get("files", {}))
    if info.get("format_version") not in (1, 2) or info.get("game") != str(game) or not set(FILES) <= names <= ALLOWED_FILES or set(info.get("installed", {})) != names or info.get("phase") not in ("installed", "installing"):
        raise ValueError("Unsupported or mismatched installation record")
    backup = (store / info["backup"]).resolve()
    if not backup.is_relative_to((store / "backups").resolve()):
        raise ValueError("Backup path is outside the NoHDR backup directory")
    validate_backups(backup, info)
    for name in names:
        installed = game / name
        if installed.exists() and not name.endswith(".ini"):
            acceptable = {info["installed"][name]}
            if info["phase"] == "installing":
                acceptable.add(info["files"][name]["sha256"])
            if sha(installed) not in acceptable:
                raise ValueError(f"{name} has changed since installation. Move that modified file aside before restoring.")
    for name in names:
        if name.endswith(".ini") and (game / name).is_file():
            atomic_copy(game / name, backup / "after-use" / name)
    restore_originals(game, backup, info)
    state.rename(backup / "restored-state.json")
    print("Restored the previous files. Backups and used INI settings have been retained.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("install", "restore", "status"))
    parser.add_argument("--game", type=Path, help="Game root or End/Binaries/Win64 (detects Remake/Rebirth)")
    parser.add_argument("--release", type=Path, default=ROOT / "release")
    parser.add_argument("--disable-dinput8", action="store_true", help="Back up and disable an existing dinput8 HDR patch")
    parser.add_argument("--with-reshade", action="store_true", help="Use compatible ReShade/ShaderToggler files already in Win64")
    parser.add_argument("--mod-dir", type=Path, help="Extracted folder with dxgi.dll, ShaderToggler.addon64 and ShaderToggler.ini")
    parser.add_argument("--keep-hotkeys", action="store_true", help="Preserve supplied bindings instead of the Mac bindings")
    parser.add_argument("--dry-run", action="store_true", help="Validate installation inputs without changing files")
    args = parser.parse_args()
    try:
        game = choose_game(args.game)
        if args.action == "install":
            install(game, args.release, args.disable_dinput8, args.with_reshade, args.mod_dir, args.keep_hotkeys, args.dry_run)
        elif args.action == "restore":
            if args.dry_run:
                raise ValueError("--dry-run is supported for install only")
            restore(game)
        else:
            print(game)
            print("Installation recorded" if (game / ".ff7-nohdr/state.json").exists() else "No installer record (manual installations do not create one)")
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"Error: {error}\n")


if __name__ == "__main__":
    main()
