# FF7 Rebirth NoHDR for Mac / CrossOver

An experimental fix for the excessively bright or washed-out picture in **Final Fantasy VII Rebirth** running through **CrossOver with D3DMetal**. It reports an SDR display to the game so Rebirth chooses SDR output.

The fix loads through `xinput1_3.dll` and preserves your existing FFVIIHook. It uses CrossOver's DXGI implementation; it does not install a replacement `dxgi.dll`.

## Tested status

Rebirth opens normally and the excessive brightness is fixed on the development setup: **CrossOver 26.3, Steam build 23447986, D3DMetal**. The game log confirms that SDR was selected. Extended gameplay and other CrossOver versions have not been validated.

**Final Fantasy VII Remake is untested.** Its imports suggest that a similar approach may work, but this installer supports Rebirth only.

## Install

Requirements: CrossOver with D3DMetal, the Steam version of Rebirth, **Python 3.9 or newer**, and [FFVIIHook for Rebirth by emoose](https://www.nexusmods.com/finalfantasy7rebirth/mods/4). Download FFVIIHook separately and install it according to its instructions first. The original FFVIIHook DLL is not included here.

1. Quit Rebirth.
2. [Download this repository as a ZIP](https://github.com/schaefchens/ff7-rebirth-nohdr-hack-for-mac-crossover/archive/refs/heads/main.zip) and extract it. Keep the whole folder together; the prebuilt loader is included in `release/`.
3. Double-click **Install NoHDR.command**. It finds Rebirth in CrossOver bottles, or asks for its `End/Binaries/Win64` folder. If macOS prevents opening the script, run the Terminal command below instead.
4. In CrossOver, select the game's bottle, open **Run Command**, and run `winecfg`. On its **Libraries** tab, add `xinput1_3`, edit the override, and select **Native then Builtin**. Apply the change.
5. Start Rebirth normally from Steam.

If Python is missing, install it from [python.org](https://www.python.org/downloads/macos/) and try again. No compiler is needed to use the included DLL.

For Terminal installation, open Terminal in the extracted repository folder and run:

```sh
python3 scripts/manage.py install
```

To select the game explicitly:

```sh
python3 scripts/manage.py install --game "/path/to/FINAL FANTASY VII REBIRTH/End/Binaries/Win64"
```

The installer checks FFVIIHook's export names and ordinals against the loader before changing anything. It saves the original files and their checksums under `Win64/.ff7-nohdr/backups/`.

After installation, the DLL layout is:

```text
End/Binaries/Win64/
├── xinput1_3.dll              # This project's HDR loader
├── FFVIIHook/
│   └── xinput1_3.dll          # Your original FFVIIHook, unchanged
└── .ff7-nohdr/               # Local installation record and backups
```

Keep your FFVIIHook configuration files in their existing locations. The loader preserves all 217 names and ordinals from the tested FFVIIHook interface, including its XInput forwarding.

### Existing HDR patches

The installer stops if a local `dxgi.dll` or `dxgi_orig.dll` is present. Uninstall that proxy using its own instructions before installing this fix. DXGI proxy experiments caused startup failures on the tested CrossOver setup.

An existing `dinput8.dll` also stops installation. If you know it is an older HDR patch that you want to disable, use:

```sh
python3 scripts/manage.py install --disable-dinput8
```

That option backs up the DLL before removing it and restores it during uninstall. Check what the DLL belongs to before using this option; other mods may use the same filename.

Leave Steam launch options clear unless you need them for another purpose. Commands such as `WINEDLLOVERRIDES=... %command%` are Unix shell syntax and do not belong in Windows Steam's launch options inside the bottle.

## Restore the previous files

Quit Rebirth and double-click **Restore previous DLLs.command**, or run:

```sh
python3 scripts/manage.py restore
```

Add `--game "/path/to/Win64"` if needed. Restore checks the backups and puts the previous DLLs back. It retains the backup directory and refuses to overwrite files that another mod has changed since installation. The Wine library override is managed separately in `winecfg`.

To check whether this installer has a record for the game:

```sh
python3 scripts/manage.py status
```

## Checking the result

The loader writes `%USERPROFILE%\rebirth-hdrfix.log` inside the bottle, normally under:

```text
<bottle>/drive_c/users/<Windows user>/rebirth-hdrfix.log
```

A working run should contain `FF7 Rebirth NoHDR v5 loaded` and `GetDesc1: reported SDR`. When the game sets its swap-chain colour space, `SetColorSpace1: requested=0 ... (SDR accepted)` confirms SDR selection.

A 10-bit swap chain (`format=24`) can still carry SDR. The patch changes advertised display capabilities; it does not force an 8-bit framebuffer or reinterpret HDR pixels as SDR. The display-settings label alone is not a reliable success check.

For an issue report, include CrossOver version, graphics backend, game build, the log above, and whether startup or brightness failed. Review logs for personal paths before sharing them.

## Build from source

Install Python 3.9+ and MinGW-w64. On macOS with Homebrew:

```sh
brew install mingw-w64
python3 build.py
```

This builds the x86-64 Windows loader and its checksum metadata into `release/`. The default export interface is recorded in `src/ffviihook_exports.json`, so building does not require FFVIIHook itself. To read the interface from your own original DLL instead:

```sh
python3 build.py --ffviihook "/path/to/original/xinput1_3.dll"
```

Rebuilding against different exports does not establish compatibility with a different FFVIIHook version or game. Keep the DLL and its matching `build-info.json` together.

### Validation

```sh
python3 -m unittest discover -s tests -v
```

The tests check installation, backup integrity, failed-install recovery, mod conflicts, and restoration. CI also builds the loader and verifies its exports.

An optional runtime test requires MinGW-w64 and a CrossOver bottle configured for D3DMetal:

```sh
python3 tools/smoke_test.py --bottle "Steam" --crossover "/Applications/CrossOver.app"
```

It builds a test-only XInput stand-in in a temporary directory and checks forwarding, SDR reporting, and D3D12 device creation. It does not change the installed game's DLLs. This catches the D3DMetal vtable-metadata regression that caused an earlier development build to crash.

## Implementation and credits

The XInput loader patches the executable's DXGI factory imports before the game's entry point. It also scans nearby modules briefly for later imports. Returned DXGI interfaces use shadow vtables, including the metadata preceding D3DMetal's method pointers. Output descriptions report SDR, HDR10/scRGB capability queries are filtered, and the game's colour-space requests pass through to CrossOver.

Based on the MIT-licensed [Witcher 3 Mac HDR fix by tholtman1-del](https://github.com/tholtman1-del/witcher3-mac-hdr-fix), adapted for Rebirth's startup sequence and D3DMetal interfaces. See [LICENSE](LICENSE).

[FFVIIHook](https://www.nexusmods.com/finalfantasy7rebirth/mods/4) is by emoose and is a separate dependency with its own permissions. This repository includes this project's loader, source, API export names, and tests; it does not redistribute FFVIIHook, game binaries, or the Nexus DXGI HDR mod.
