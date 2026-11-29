# FF7 Remake / Rebirth NoHDR + ReShade for Mac / CrossOver

Experimental loaders for **Final Fantasy VII Remake Intergrade** and **Final Fantasy VII Rebirth** on CrossOver with D3DMetal. They report an SDR display to fix excessive brightness, preserve FFVIIHook, and optionally load the supported ReShade / ShaderToggler mods for HUD and combat-effect controls.

**Rebirth can still produce a delayed fatal error. This is an experimental snapshot, not a stability release.**

| Game | Tested path | Current evidence |
| --- | --- | --- |
| Remake | CrossOver 26.3, D3DMetal, DirectX 11 (`-dx11`) | Brightness and toggles work. The previous save/title/reload failure could no longer be reproduced in the latest user retest; an isolated six-cycle rendering/cleanup test also passed. |
| Rebirth | CrossOver 26.3, D3DMetal, DirectX 12 | Brightness and toggles work, but a delayed fatal error was subsequently reproduced. Its cause remains unresolved. |

See [known issues and testing limits](docs/KNOWN_ISSUES.md) before installing. Other CrossOver versions, graphics backends and dependency versions have not been established as compatible.

## Choose an installation method

- **[Manual installation: copy the files yourself](docs/MANUAL_INSTALL.md)** — no Python or compiler required; includes exact file locations, hotkeys, updating and removal.
- **Installer** — Python 3.9+; backs up affected files, validates dependencies, sets Mac-friendly shortcuts and can restore the previous files.

[Download the repository ZIP](https://github.com/schaefchens/ff7-remake-rebirth-nohdr-reshade-nohudnofx-hack-for-mac-crossover/archive/refs/heads/main.zip), extract it and keep the whole folder together. Prebuilt loaders are in `release/remake/` and `release/rebirth/`. Pick the loader for your game; the DLLs are different.

## Dependencies

Install the original **FFVIIHook by emoose** for your game first:

| Game | FFVIIHook | Optional HUD / effects mod by Gametism |
| --- | --- | --- |
| Remake | [FFVIIHook](https://www.nexusmods.com/finalfantasy7remake/mods/74) | [No HUD / no VFX mod](https://www.nexusmods.com/finalfantasy7remake/mods/1885) |
| Rebirth | [FFVIIHook](https://www.nexusmods.com/finalfantasy7rebirth/mods/4) | [No HUD / no VFX mod](https://www.nexusmods.com/finalfantasy7rebirth/mods/419) |

Download third-party mods separately. This repository includes none of their DLLs, add-ons or shader lists. For HUD/effects support, **the exact tested ReShade and game-specific ShaderToggler builds are required**; see [versions and SHA-256 checksums](docs/COMPATIBILITY.md). A newer download is not automatically compatible.

## Installer

Quit **both games** before installation or restoration. If an earlier version of this installer is recorded, restore it first. For an existing manual installation, follow the [manual update instructions](docs/MANUAL_INSTALL.md#updating-an-existing-installation).

For the brightness fix alone, double-click **Install NoHDR.command**. It detects both games in CrossOver bottles and asks you to select one if necessary. Alternatively, open Terminal in this repository folder:

```sh
python3 scripts/manage.py install --game "/path/to/GAME/End/Binaries/Win64"
```

For HUD/effects support, extract your game's mod into a separate folder containing `dxgi.dll`, `ShaderToggler.addon64` and `ShaderToggler.ini`, then run:

```sh
python3 scripts/manage.py install \
  --game "/path/to/GAME/End/Binaries/Win64" \
  --mod-dir "/path/to/extracted/mod"
```

If those three mod files are already in the game's Win64 folder, double-click **Install HUD and effects.command**, or use `install --with-reshade`. The installer saves the original files, renames the supported ReShade DLL to `ReShade64.dll`, and removes its local `dxgi.dll` entry. It remaps the downloaded shader configuration's shortcuts without changing its shader lists. `--keep-hotkeys` preserves the supplied bindings instead. `--dry-run` validates an install without changing files.

After either installation method:

1. In CrossOver, select the game's bottle, open **Run Command** and run `winecfg`.
2. On **Libraries**, add `xinput1_3`, edit it and select **Native then Builtin**. Apply.
3. For **Remake**, put `-dx11` in its Steam launch options to match the tested path. Rebirth uses DirectX 12. Start the game from Steam.

The installer does not change Wine settings, Steam launch options or Engine.ini. If an existing `dinput8.dll` is an old HDR patch you want to disable, add `--disable-dinput8`; it will be backed up. Unrelated DXGI proxy chains must be removed using their own instructions before installation.

The resulting layout is:

```text
End/Binaries/Win64/
├── xinput1_3.dll                 This project's game-specific loader
├── FFVIIHook/xinput1_3.dll       Your original FFVIIHook
├── ReShade64.dll                Optional: your mod's renamed dxgi.dll
├── ShaderToggler.addon64         Optional: your game's add-on
├── ShaderToggler.ini             Optional: your game's shader groups
├── ReShade.ini                   Optional: overlay settings
└── .ff7-nohdr/                   Installer record and backups
```

Leave FFVIIHook's other configuration files where its instructions place them. No local `dxgi.dll` is used after installation.

## Controls

The installer uses **F6 for HUD**, **F7 for maximum combat-effect reduction**, **F8 for the ReShade overlay**, **F9 for bloom**, **F10 for fog**, and **Backspace for the lighter combat-effect reduction**. F1–F5 provide additional game-specific controls. See the [complete shortcut table and manual key settings](docs/CONTROLS.md).

Use `fn` with the function keys if macOS assigns them system functions. The default bindings avoid F11/Exposé and F12/screenshots. To find other mod settings, open F8 → Add-ons → ShaderToggler and expand the groups. Effects already disabled by another configuration may show no visible change.

## Restore or inspect

Quit both games. Double-click **Restore previous DLLs.command**, or run:

```sh
python3 scripts/manage.py restore --game "/path/to/GAME/End/Binaries/Win64"
python3 scripts/manage.py status --game "/path/to/GAME/End/Binaries/Win64"
```

Backups are retained under `Win64/.ff7-nohdr/backups/`. Restore validates them and refuses to overwrite DLLs changed after installation. Used INI settings are saved under the backup's `after-use/` before the original settings are restored. Wine overrides are managed separately. Manual installations have their own [removal steps](docs/MANUAL_INSTALL.md#removal).

## Logs, source and tests

The loader writes `%USERPROFILE%\remake-hdrfix.log` or `%USERPROFILE%\rebirth-hdrfix.log` in the bottle. `GetDesc1: reported SDR` confirms filtered display capabilities; `SetColorSpace1: ... (SDR accepted)` confirms an accepted SDR request when the game makes one. A 10-bit swap chain can still carry SDR; the HDR menu label alone does not establish whether output is HDR.

For a report, include the game/build, CrossOver version, backend, dependency checksums, reproduction steps and relevant log excerpts. Review logs for personal paths before sharing. [Known issues](docs/KNOWN_ISSUES.md) describe the outstanding Rebirth crash.

Build and run the installer tests:

```sh
brew install mingw-w64
python3 build.py --game rebirth --output build/local/rebirth
python3 build.py --game remake --output build/local/remake
python3 -m unittest discover -s tests -v
```

See [development and isolated runtime tests](docs/DEVELOPMENT.md). CI builds both variants and verifies exports; it cannot establish game stability on CrossOver. The included prebuilt DLLs preserve the game-tested development snapshots; the public source was subsequently consolidated into game-specific build paths. A rebuild is not guaranteed to be byte-identical.

Based on [tholtman1-del's Witcher 3 Mac HDR fix](https://github.com/tholtman1-del/witcher3-mac-hdr-fix), with the XInput chain and FF7 / ReShade compatibility work added here. See [LICENSE](LICENSE) and [third-party credits](THIRD_PARTY.md).
