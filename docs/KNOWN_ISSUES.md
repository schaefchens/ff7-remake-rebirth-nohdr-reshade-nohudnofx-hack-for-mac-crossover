# Known issues and test status

Status recorded 29 November 2026. Both paths are experimental.

## Rebirth: delayed fatal error remains unresolved

The game opens, the excessive brightness is fixed, and HUD / combat-effect controls work on the tested CrossOver 26.3 + D3DMetal + DirectX 12 setup. After further use, a fatal error could still be provoked, although it took a while.

The failure has not yet been isolated to a particular component or lifecycle. The current Rebirth binary is being preserved for further diagnosis; **this snapshot does not fix or claim to fix that delayed fatal error**. Short rendering tests do not cover long gameplay sessions, save transitions or every resource lifetime in the game.

For diagnosis, record the exact sequence (including save/title transitions), elapsed time, game build, dependency hashes and relevant loader / ReShade logs. No private gameplay logs or crash dumps are bundled here.

## Remake: cleanup fix passed the latest retest

Previously, Remake could crash on shutdown or freeze/go black after loading a save, returning to title and loading another. Its DirectX 11 compatibility path now defers ReShade resource-tracker destruction from D3DMetal's native callback context to a Windows worker, and drains callbacks at device/resource lifecycle boundaries.

In the latest user retest, the previously provoked save/title/reload failure could no longer be reproduced. An isolated DirectX 11 test completed six full device/add-on/runtime lifecycles with the filter alternating on and off, 6,144 threaded buffer lifetimes, 11,520 temporary shader lifetimes, twelve pixel readbacks, and clean process exit. An older development loader failed that test.

This evidence supports the cleanup change. It does not establish that every shutdown, save transition or long session is free of crashes. Rebirth's later failure also prevents treating the combined project as stable.

## Supported dependencies and graphics paths

The compatibility patches target one exact ReShade DLL. An unknown build is rejected before patching; the process exits with code 202 and records the rejection. Use [the tested hashes](COMPATIBILITY.md), rather than renaming a different ReShade download and expecting it to work.

Remake was tested with `-dx11`; Rebirth uses DirectX 12. CrossOver graphics backends other than D3DMetal and arbitrary newer dependency versions have not been validated. CI checks source builds and installation behavior on Linux, not either game's runtime stability.

## Controls or menu labels can be misleading

F11 can invoke macOS Exposé, and F12 can trigger screenshots. Use the [Mac bindings](CONTROLS.md), with `fn` if required. Close the game before editing INIs because the add-on may save its active settings on exit.

A shader toggle may have no visible effect if another mod or Engine.ini already disables the effect. A visible HDR settings label, or a 10-bit swap-chain format, does not by itself establish HDR output. Check the loader log for SDR reporting and accepted SDR colour-space requests.
