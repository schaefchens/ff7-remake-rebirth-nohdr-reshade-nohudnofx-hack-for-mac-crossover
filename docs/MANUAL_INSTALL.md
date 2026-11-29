# Manual installation

These steps use Finder and a text editor. Python and a compiler are not required. Read the [current limitations](KNOWN_ISSUES.md): **Rebirth's delayed fatal error is unresolved**.

## 1. Download and back up

1. Download and extract [this repository](https://github.com/schaefchens/ff7-remake-rebirth-nohdr-reshade-nohudnofx-hack-for-mac-crossover/archive/refs/heads/main.zip).
2. Install the original FFVIIHook for [Remake](https://www.nexusmods.com/finalfantasy7remake/mods/74) or [Rebirth](https://www.nexusmods.com/finalfantasy7rebirth/mods/4), following that mod's instructions. Its original `xinput1_3.dll` is required.
3. Quit Remake and Rebirth. Keep them closed while changing DLLs or configuration files; a running mod can overwrite edited settings on exit.
4. In Steam, browse the game's installed files, then open **End → Binaries → Win64**. All destinations below refer to this folder, which contains `ff7remake_.exe` or `ff7rebirth_.exe`.
5. Create a backup folder **outside Win64**. Copy any existing `xinput1_3.dll`, `FFVIIHook` subfolder, `dxgi.dll`, `dxgi_orig.dll`, `dinput8.dll`, `ReShade64.dll`, `ShaderToggler.addon64`, `ShaderToggler.ini` and `ReShade.ini` into it, preserving their folder layout. Keep a note of files originally absent.

A typical CrossOver Steam installation is:

```text
~/Library/Application Support/CrossOver/Bottles/<bottle>/drive_c/
  Program Files (x86)/Steam/steamapps/common/<GAME>/End/Binaries/Win64
```

`<GAME>` is `FINAL FANTASY VII REMAKE` or `FINAL FANTASY VII REBIRTH`. External Steam libraries may be elsewhere. If `.ff7-nohdr/state.json` exists, use the installer's Restore command first so its backup record remains accurate. If `FFVIIHook/xinput1_3.dll` already exists, read the update section below before moving anything.

## 2. Preserve FFVIIHook and copy the loader

For a fresh installation:

1. Create a folder named **FFVIIHook** inside Win64.
2. **Move the original FFVIIHook `xinput1_3.dll`** from Win64 into this new folder. Keep its filename `xinput1_3.dll`. Leave FFVIIHook's other configuration files in their existing locations.
3. Copy this project's matching loader into Win64:

| Your game | Copy from this repository | Destination |
| --- | --- | --- |
| Remake | `release/remake/xinput1_3.dll` | `Win64/xinput1_3.dll` |
| Rebirth | `release/rebirth/xinput1_3.dll` | `Win64/xinput1_3.dll` |

There must now be **two different files**: our loader at the top level and the original mod inside `FFVIIHook/`. Never copy our loader into that subfolder; that creates a loading loop.

For the brightness fix alone, continue at step 4. Move old local ReShade / ShaderToggler files out of Win64 if you want this mode; the loader automatically enables the supported ReShade path when `ShaderToggler.addon64` is present. An old HDR `dinput8.dll` must also be moved aside. Remove unrelated DXGI proxy chains using their own uninstall instructions.

## 3. Optional HUD and effects controls

1. Separately download the Gametism mod for [Remake](https://www.nexusmods.com/finalfantasy7remake/mods/1885) or [Rebirth](https://www.nexusmods.com/finalfantasy7rebirth/mods/419).
2. Extract it into a temporary folder. Use the **exact tested builds** in [COMPATIBILITY.md](COMPATIBILITY.md); other ReShade builds are rejected by the loader. The two games require different ShaderToggler versions and shader lists.
3. In that extracted folder, rename the mod's **`dxgi.dll` to `ReShade64.dll`**.
4. Copy `ReShade64.dll`, `ShaderToggler.addon64` and `ShaderToggler.ini` into Win64. If this same mod's `dxgi.dll` was already installed there, move that old `dxgi.dll` into your backup folder. There must be **no local dxgi.dll** left in Win64. Do not replace an unrelated proxy by guessing that it belongs to ReShade.
5. If Win64 has no `ReShade.ini`, copy this project's `profiles/ReShade.ini` there. If one exists, preserve it and edit only `KeyOverlay=119,0,0,0` under `[INPUT]` to use F8. Add the section/key if absent. `[OVERLAY]` → `TutorialProgress=4` skips the tutorial.
6. Set Mac-friendly shortcuts in your downloaded `ShaderToggler.ini` using the [controls table](CONTROLS.md#editing-shadertogglerini-by-hand). Edit `ToggleKey` in each named group; preserve all shader hashes and other settings. Alternatively, use F8 → Add-ons → ShaderToggler in the running game to choose keys, then let the game exit normally to save them.

Final layout:

```text
Win64/
├── ff7remake_.exe OR ff7rebirth_.exe
├── xinput1_3.dll                  From release/<your game>/
├── FFVIIHook/
│   └── xinput1_3.dll              Original FFVIIHook by emoose
├── ReShade64.dll                 Your downloaded mod's renamed dxgi.dll
├── ShaderToggler.addon64          Your game's downloaded add-on
├── ShaderToggler.ini              Your game's downloaded configuration
└── ReShade.ini                   Your existing settings or profiles/ReShade.ini
```

The last four files are optional for NoHDR alone. This project supplies only the F8 overlay template; it does not supply the third-party DLLs, add-on or shader lists.

## 4. Enable the Wine override and launch

1. In CrossOver select the game's bottle, open **Run Command**, enter `winecfg` and run it.
2. Open **Libraries**, add `xinput1_3`, click **Edit**, choose **Native then Builtin**, and apply.
3. For **Remake**, set its Steam launch options to **`-dx11`**, matching the tested graphics path. Use the normal DirectX 12 path for Rebirth. Both were tested with D3DMetal enabled in CrossOver.
4. Launch through Steam. F6 toggles HUD, F7 reduces combat effects and F8 opens ReShade if installed. See [all controls](CONTROLS.md). Your keyboard may require `fn` with function keys.

Windows Steam launch options accept the game argument `-dx11`; do not paste Unix shell commands such as `WINEDLLOVERRIDES=... %command%` there.

The loader log is normally `<bottle>/drive_c/users/<Windows user>/remake-hdrfix.log` or `rebirth-hdrfix.log`. Check for `GetDesc1: reported SDR`. If ReShade fails compatibility validation, use the checksums in [COMPATIBILITY.md](COMPATIBILITY.md); do not bypass its version checks.

## Updating an existing installation

Quit both games and back up the current files first.

- **An installer record exists:** use Restore before installing a new version. Do not manually replace DLLs while its record is active.
- **Already using the manual XInput chain:** leave the original `FFVIIHook/xinput1_3.dll` alone. Replace only the top-level `Win64/xinput1_3.dll` with the loader for the same game. Check whether the new release requires different dependencies before copying add-ons or configurations.
- **Updating FFVIIHook itself:** its new original DLL belongs in `FFVIIHook/xinput1_3.dll`, never over our top-level loader. The bundled loaders expect the 217 exports recorded in `src/ffviihook_exports.json`; an untested FFVIIHook interface may require a source rebuild and further testing.

## Removal

Quit both games. Restore each file from your own backup to its original location. Remove files introduced by this setup that did not exist originally. For a fresh manual chain, the essential reversal is:

1. Remove our top-level `Win64/xinput1_3.dll`.
2. Move the original `FFVIIHook/xinput1_3.dll` back to `Win64/xinput1_3.dll`; remove the now-empty subfolder if you created it.
3. Remove the optional ReShade / ShaderToggler files added here, or restore their original copies and filenames from backup.
4. Review the Wine override and Steam launch options separately; keep whatever your restored mods require.

The installer cannot restore a manual installation because it has no snapshot of the previous files.

To temporarily try NoHDR alone, quit and move `ShaderToggler.addon64` and `ReShade64.dll` outside Win64. Leave the two XInput DLLs in place. This is a diagnostic option; it has not established the cause of Rebirth's delayed crash.
