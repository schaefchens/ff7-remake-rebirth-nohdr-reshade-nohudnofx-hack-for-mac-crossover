# HUD and effects controls

The installer sets the bindings below in your own downloaded ShaderToggler.ini. Manual installations can set them by hand or choose them in F8 → Add-ons → ShaderToggler. Expand a group to inspect its other settings. Toggle groups suppress their matched shaders; preserve the game-specific shader lists.

**F8** opens the ReShade overlay (`[INPUT]` → `KeyOverlay=119,0,0,0` in ReShade.ini). Use `fn` with function keys when required by macOS. F11 and F12 are deliberately unused because of Exposé and screenshot conflicts. No numpad is needed for these bindings.

## Rebirth

| Group name in ShaderToggler | Key | ToggleKey value |
| --- | --- | --- |
| SWING TRAILS | F1 | 1879048192 |
| CLEAN WINDOWS | F2 | 1895825408 |
| HUD | F6 | 1962934272 |
| COMBAT FX (OFF) - REMOVES ALL PARTICLE FX | F7 | 1979711488 |
| BLOOM | F9 | 2013265920 |
| FOG (LESS) | F10 | 2030043136 |
| COMBAT FX (LESS) | Backspace | 134217728 |

## Remake

| Group name in ShaderToggler | Key | ToggleKey value |
| --- | --- | --- |
| SWING TRAILS | F1 | 1879048192 |
| IN-WORLD ICONS | F2 | 1895825408 |
| BULLET TRACERS | F3 | 1912602624 |
| COMBAT DISTORTION FX | F4 | 1929379840 |
| HIT FX (SMOKE) | F5 | 1946157056 |
| HUD | F6 | 1962934272 |
| HIT FX (OFF) | F7 | 1979711488 |
| BLOOM | F9 | 2013265920 |
| FOG/VOLUMETRIC LIGHT | F10 | 2030043136 |
| HIT FX (LESS) | Backspace | 134217728 |

## Editing ShaderToggler.ini by hand

1. Quit the game and wait for it to exit fully.
2. Back up ShaderToggler.ini. Open it in a plain-text editor.
3. Find each `[GTGroup<number>]` section by its `Name=` entry, rather than assuming group numbers match between versions.
4. Replace that group's `ToggleKey=` with the decimal value in the table. Leave shader hashes, startup activation, group counts and other settings unchanged.
5. Save, launch and test. Never edit the INI while the game is running; the add-on may overwrite it on exit.

For example, the section whose name is HUD should contain these fields (keep its other existing fields):

```ini
Name=HUD
ToggleKey=1962934272
```

These tested add-ons store a simple key's Windows virtual-key code shifted left by 24 bits. F6 is 117, hence `117 << 24 = 1962934272`. The table supplies the values so manual users do not need a calculator. ReShade's overlay setting uses its separate comma-separated format.

To choose another binding, open F8 → Add-ons → ShaderToggler, expand the group and use its key control. The mod's other group options are available there as well. Let the game exit normally after changing them, then back up the saved INI. The installer option `--keep-hotkeys` preserves the keys in a supplied configuration.

Some effects can already be disabled by Engine.ini or another mod, so a key can work without an obvious visual difference. ShaderToggler affects shader groups; it does not expose every engine rendering option.
