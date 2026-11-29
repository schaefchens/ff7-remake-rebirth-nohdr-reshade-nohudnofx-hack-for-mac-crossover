# Development and verification

## Source paths

`src/hdrfix.c` and `src/xinput_bridge.c` build the common XInput / SDR loader. `build.py --game remake` defines `FF7_REMAKE`; Rebirth is the default. Each build preserves the original FFVIIHook export names and ordinals, with non-XInput entries forwarded to `FFVIIHook/xinput1_3.dll`.

DXGI factory imports are hooked before the game entry point. Display descriptions and HDR capability queries are filtered, while colour-space requests pass through. Shadow vtables preserve the 32-pointer prefix needed for D3DMetal's native C++ metadata. Framebuffer formats are not forced to 8-bit.

When ShaderToggler.addon64 is present, ReShade64.dll loads outside DllMain, after XInput initialization and system D3D12 preloading. Version-specific compatibility code checks image metadata and code fingerprints before applying in-memory changes. It does not modify the user's on-disk ReShade binary.

- `reshade_lifetime.h`: avoids invalid resource-description calls during D3DMetal destruction in the common ReShade resource-unregistration path.
- `reshade_d3d11.h` (Remake): selects legacy D3D11 resource/view paths where D3DMetal's newer interface methods are unsupported.
- `reshade_d3d11_cleanup.h` (Remake): queues tracker destruction from native callbacks without Windows calls there, processes callbacks on a Windows worker, and drains them at API lifecycle boundaries before handles can be reused. A bounded queue retains trackers and logs if exhausted; the successful stress test did not overflow it.
- `crash_trace.h` (Remake): diagnostic exception logging; it does not handle or suppress faults.

Unsupported ReShade code is rejected with process exit 202. Do not remove fingerprints to force an unknown version through the patches.

## Build and installer tests

Use Python 3.9+ and MinGW-w64 (`brew install mingw-w64` on macOS):

```sh
python3 build.py --game rebirth --output build/local/rebirth
python3 build.py --game remake --output build/local/remake
python3 -m unittest discover -s tests -v
```

To inspect a different original FFVIIHook interface, pass `--ffviihook /path/to/original/xinput1_3.dll`. New exports or a successful compile do not establish runtime compatibility. Keep each DLL with its generated build-info.json. Installer selection can point at a local build with `--release build/local`.

The bundled DLLs are preserved game-tested development snapshots, with their hashes and provenance recorded in release metadata. Public source was subsequently consolidated into game-specific build paths. Rebuilds are not guaranteed to reproduce those exact bytes. Do not silently overwrite the bundled files when running routine build checks.

Unit tests use temporary synthetic PE / mod fixtures. They verify game selection, exports and checksums, dependency rejection before mutation, backup integrity, rollback after a failed installation, restoration of old installer records, preservation of edited preferences, and rejection of changed DLLs or unsafe paths. CI runs these tests and compiles both variants on Ubuntu; it does not run CrossOver.

## Isolated runtime tests on macOS

These require a D3DMetal-enabled CrossOver bottle and MinGW-w64. They use a temporary directory, build a test-only XInput stand-in and compile the current source. Installed game files and downloaded mod files are not changed. Runtime tests may open temporary rendering windows. Run them while the games are closed.

For the core NoHDR path, choose either game variant:

```sh
python3 tools/smoke_test.py --game rebirth --bottle Steam \
  --crossover "/Applications/CrossOver.app"
```

This checks XInput forwarding, SDR capabilities and D3D12 device creation, including the vtable-metadata regression that previously caused a startup crash.

For optional ReShade support, supply the supported game-specific mod DLLs in a separate directory:

```sh
python3 tools/render_test.py --game remake --bottle Steam \
  --crossover "/Applications/CrossOver.app" --mod-dir "/path/to/remake/mod"
python3 tools/render_test.py --game rebirth --bottle Steam \
  --crossover "/Applications/CrossOver.app" --mod-dir "/path/to/rebirth/mod"
```

The runner validates dependency checksums and uses synthetic configurations. It never copies game shader lists into the repository. Logs and the tested loader hash are saved under the ignored `build/runtime/` directory.

The Remake probe performs six D3D11 device/add-on/runtime lifecycles, including resource and shader churn with GPU work in flight. It alternates a synthetic ShaderToggler filter and verifies rendered pixel values in each lifecycle, testing actual filtering as well as cleanup. The Rebirth probe creates threaded D3D12 resources, renders 60 frames and shuts down; it does not test a matched game shader or extended gameplay.

A passing probe is narrower evidence than playing the game. In particular, it does not resolve [Rebirth's delayed fatal error](KNOWN_ISSUES.md).

## Distribution

The repository ZIP contains the installer, manual guide, source and our two prebuilt loaders. Third-party dependencies must be obtained separately. Keep private experiments, logs, downloaded mods, backups and generated build outputs out of commits. `release/SHA256SUMS` and each game's metadata identify the included loaders.
