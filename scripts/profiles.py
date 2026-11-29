"""Tested game/dependency profiles. Third-party binaries and shader lists are not bundled."""

RESHADE_SHA256 = "ec9245d05c11751f2ac0d2256e6921ad8fb36be9172ef6d587856591eb729a25"
RESHADE_VERSION = "6.7.3.2148"
GAMES = {
    "rebirth": {
        "id": "ff7rebirth", "title": "Rebirth", "folder": "FINAL FANTASY VII REBIRTH",
        "exe": "ff7rebirth_.exe", "addon_version": "1.3.9.0",
        "addon_sha256": "6307d48e1bc89e33bd5e5ed958446de48660e3dfe70c685c3cb5ff0022e2d1f9",
        "keys": {"HUD": 117, "BLOOM": 120, "FOG (LESS)": 121,
                 "SWING TRAILS": 112, "CLEAN WINDOWS": 113, "COMBAT FX (LESS)": 8,
                 "COMBAT FX (OFF) - REMOVES ALL PARTICLE FX": 118},
    },
    "remake": {
        "id": "ff7remake", "title": "Remake", "folder": "FINAL FANTASY VII REMAKE",
        "exe": "ff7remake_.exe", "addon_version": "1.3.3.0",
        "addon_sha256": "52a3d595da886077e4d7e6c17017f7d68445e453ecbb055485a631197ecb0e5b",
        "keys": {"HUD": 117, "IN-WORLD ICONS": 113, "BULLET TRACERS": 114,
                 "COMBAT DISTORTION FX": 115, "SWING TRAILS": 112, "HIT FX (SMOKE)": 116,
                 "HIT FX (LESS)": 8, "HIT FX (OFF)": 118,
                 "FOG/VOLUMETRIC LIGHT": 121, "BLOOM": 120},
    },
}


def compatibility(game):
    profile = GAMES[game]
    return {"reshade_version": RESHADE_VERSION, "reshade_sha256": RESHADE_SHA256,
            "shader_toggler_version": profile["addon_version"],
            "shader_toggler_sha256": profile["addon_sha256"],
            "status": "experimental; Rebirth delayed fatal error remains unresolved" if game == "rebirth"
            else "experimental; user retest and isolated reload stress test passed"}
