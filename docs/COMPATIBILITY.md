# Tested dependency profiles

The optional compatibility path targets **ReShade 6.7.3.2148**, with different ShaderToggler builds for each game. Version strings alone are insufficient; the installer checks the complete SHA-256 values below. The loader independently fingerprints the ReShade code it patches and rejects unknown builds.

Download the dependencies from the links in the [README](../README.md#dependencies). This repository does not bundle them. The latest Nexus archive may differ from the tested files; use an appropriate archived version if available. If the exact files are unavailable, use NoHDR alone rather than bypassing checks. ReShade's add-on support is required.

| Dependency | Version | SHA-256 |
| --- | --- | --- |
| ReShade (both games) | 6.7.3.2148 | `ec9245d05c11751f2ac0d2256e6921ad8fb36be9172ef6d587856591eb729a25` |
| Rebirth ShaderToggler | 1.3.9.0 | `6307d48e1bc89e33bd5e5ed958446de48660e3dfe70c685c3cb5ff0022e2d1f9` |
| Remake ShaderToggler | 1.3.3.0 | `52a3d595da886077e4d7e6c17017f7d68445e453ecbb055485a631197ecb0e5b` |

The original FFVIIHook builds tested here had the following hashes:

| Game | Original FFVIIHook SHA-256 |
| --- | --- |
| Rebirth | `84c029a04c49e4d497a41f8bce47d020e862ee77e4a1a907d496dc7ebdfddf9d` |
| Remake | `d85341703dba19d9b69305c76f480f05dec61e8ba25f6bf4d16a442a0612e0b0` |

Both expose the same 217 names and ordinals recorded in `src/ffviihook_exports.json`. The installer checks this interface and the FFVIIHook marker, rather than requiring these exact original-DLL hashes. Matching exports alone do not establish that an untested FFVIIHook version works.

## Verify a download manually

On macOS, open Terminal and run this for each downloaded file, substituting its path:

```sh
shasum -a 256 "/path/to/dxgi.dll"
shasum -a 256 "/path/to/ShaderToggler.addon64"
```

Renaming dxgi.dll to ReShade64.dll does not change its checksum. Use the add-on for the correct game and its matching shader configuration. ShaderToggler.ini has no fixed checksum here because the user can change bindings and preferences; the installer checks known group names before remapping keys. `--keep-hotkeys` skips that remapping.

## Included loader snapshots

Our DLL hashes are in [release/SHA256SUMS](../release/SHA256SUMS) and the game-specific build-info.json files. From the repository's release directory, `shasum -a 256 -c SHA256SUMS` verifies both loaders.

The prebuilt files preserve the tested development binaries: Rebirth `ad3476215972f164c8a83dad175e5bcda95a9c2099f6d3180855a87b1e4b12a4`, Remake `b15507834bb4d1248d2e7a790ea3fbda126e476541e1517577938b9f51d1054c`. Source has since been consolidated into separate compile-time game paths. Compiler/environment differences and source consolidation mean rebuilt DLLs need not have identical hashes; keep a rebuild's matching metadata with it.

These hashes identify files, not a stability guarantee. See [known issues](KNOWN_ISSUES.md).
