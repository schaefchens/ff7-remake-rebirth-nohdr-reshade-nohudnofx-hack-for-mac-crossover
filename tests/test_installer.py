import json
from pathlib import Path
import struct
import tempfile
import unittest
from unittest import mock

from scripts import manage
from scripts.pe import export_layout, exports
from scripts.profiles import GAMES, compatibility


class PackagedReleaseTests(unittest.TestCase):
    def test_prebuilt_loader_checksum_and_interface(self):
        root = Path(__file__).resolve().parents[1]
        expected = json.loads((root / "src/ffviihook_exports.json").read_text())
        for game in GAMES:
            with self.subTest(game=game):
                metadata = json.loads((root / "release" / game / "build-info.json").read_text())
                loader = root / "release" / game / "xinput1_3.dll"
                self.assertEqual(manage.sha(loader), metadata["loader_sha256"])
                self.assertEqual(metadata["game"], GAMES[game]["id"])
                self.assertEqual(metadata["format_version"], 2)
                self.assertEqual(metadata["compatibility"], compatibility(game))
                self.assertEqual(export_layout(loader), expected)
                self.assertEqual(metadata["ffviihook_exports"], expected)
                for item in exports(loader):
                    if item["name"] not in ("XInputGetState", "XInputSetState"):
                        self.assertEqual(item["forwarder"], "FFVIIHook/xinput1_3." + item["name"])

    def test_release_contains_only_our_loaders_and_metadata(self):
        root = Path(__file__).resolve().parents[1]
        files = {str(p.relative_to(root / "release")) for p in (root / "release").rglob("*") if p.is_file()}
        self.assertEqual(files, {"SHA256SUMS", "remake/xinput1_3.dll", "remake/build-info.json",
                                 "rebirth/xinput1_3.dll", "rebirth/build-info.json"})


def fixture_dll(path, names=((2, "XInputGetState"), (3, "XInputSetState")), marker=b"FFVIIHook by emoose"):
    """A PE export-table fixture; never executed."""
    data = bytearray(4096)
    data[:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, 0x80)
    data[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HH", data, 0x84, 0x8664, 1)
    struct.pack_into("<HH", data, 0x94, 240, 0x2022)
    optional = 0x98
    struct.pack_into("<H", data, optional, 0x20B)
    struct.pack_into("<I", data, optional + 60, 0x200)
    struct.pack_into("<II", data, optional + 112, 0x1000, 0x600)
    section = optional + 240
    struct.pack_into("<IIII", data, section + 8, 0x800, 0x1000, 0x800, 0x200)
    base = min(ordinal for ordinal, _ in names)
    count = max(ordinal for ordinal, _ in names) - base + 1
    struct.pack_into("<IIIIII", data, 0x210, base, count, len(names), 0x1100, 0x1200, 0x1300)
    cursor = 0x600
    for index, (ordinal, name) in enumerate(names):
        struct.pack_into("<I", data, 0x300 + (ordinal - base) * 4, 0x2000)
        struct.pack_into("<I", data, 0x400 + index * 4, cursor - 0x200 + 0x1000)
        struct.pack_into("<H", data, 0x500 + index * 2, ordinal - base)
        encoded = name.encode() + b"\0"
        data[cursor:cursor + len(encoded)] = encoded
        cursor += len(encoded)
    data[0xA00:0xA00 + len(marker)] = marker
    path.write_bytes(data)
    return bytes(data)


class InstallerTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        root = Path(self.temporary.name).resolve()
        self.game, self.release = root / "game", root / "release"
        self.game.mkdir()
        self.release.mkdir()
        (self.game / "ff7rebirth_.exe").write_bytes(b"game fixture")
        self.original = fixture_dll(self.game / "xinput1_3.dll")
        fixture_dll(self.release / "xinput1_3.dll", marker=b"loader fixture")
        self.metadata = {"format_version": 1, "game": "ff7rebirth", "architecture": "x86_64",
                         "loader_sha256": manage.sha(self.release / "xinput1_3.dll"),
                         "ffviihook_exports": export_layout(self.release / "xinput1_3.dll")}
        (self.release / "build-info.json").write_text(json.dumps(self.metadata))
        self.stopped = mock.patch.object(manage, "ensure_closed")
        self.stopped.start()
        self.addCleanup(self.stopped.stop)
        quiet = mock.patch("builtins.print")
        quiet.start()
        self.addCleanup(quiet.stop)

    def test_install_restore_preserves_original_and_retains_backups(self):
        info = manage.install(self.game, self.release)
        self.assertEqual((self.game / "FFVIIHook/xinput1_3.dll").read_bytes(), self.original)
        self.assertNotEqual((self.game / "xinput1_3.dll").read_bytes(), self.original)
        manage.restore(self.game)
        self.assertEqual((self.game / "xinput1_3.dll").read_bytes(), self.original)
        self.assertFalse((self.game / "FFVIIHook/xinput1_3.dll").exists())
        self.assertTrue((self.game / ".ff7-nohdr" / info["backup"] / "restored-state.json").exists())
        self.assertFalse((self.game / ".ff7-nohdr/state.json").exists())

    def test_existing_dinput_requires_explicit_disable_and_is_restored(self):
        (self.game / "dinput8.dll").write_bytes(b"old HDR patch")
        with self.assertRaisesRegex(ValueError, "--disable-dinput8"):
            manage.install(self.game, self.release)
        self.assertFalse((self.game / ".ff7-nohdr").exists())
        manage.install(self.game, self.release, disable_dinput8=True)
        self.assertFalse((self.game / "dinput8.dll").exists())
        manage.restore(self.game)
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"old HDR patch")

    def test_restoration_refuses_to_overwrite_a_later_modification(self):
        manage.install(self.game, self.release)
        (self.game / "xinput1_3.dll").write_bytes(b"a newer mod")
        with self.assertRaisesRegex(ValueError, "has changed"):
            manage.restore(self.game)
        self.assertEqual((self.game / "xinput1_3.dll").read_bytes(), b"a newer mod")

    def test_restoration_refuses_to_remove_a_later_dinput_mod(self):
        manage.install(self.game, self.release)
        (self.game / "dinput8.dll").write_bytes(b"unrelated new mod")
        with self.assertRaisesRegex(ValueError, "has changed"):
            manage.restore(self.game)
        self.assertEqual((self.game / "dinput8.dll").read_bytes(), b"unrelated new mod")

    def test_failed_install_rolls_back_both_dlls(self):
        real_copy = manage.atomic_copy

        def fail_loader(source, target):
            if source == self.release / "xinput1_3.dll" and target == self.game / "xinput1_3.dll":
                raise OSError("simulated failed replacement")
            real_copy(source, target)

        with mock.patch.object(manage, "atomic_copy", side_effect=fail_loader):
            with self.assertRaisesRegex(OSError, "simulated"):
                manage.install(self.game, self.release)
        self.assertEqual((self.game / "xinput1_3.dll").read_bytes(), self.original)
        self.assertFalse((self.game / "FFVIIHook/xinput1_3.dll").exists())
        self.assertFalse((self.game / ".ff7-nohdr/state.json").exists())

    def test_corrupt_backup_is_detected_before_restoring_any_file(self):
        info = manage.install(self.game, self.release)
        backup = self.game / ".ff7-nohdr" / info["backup"]
        (backup / "xinput1_3.dll").write_bytes(b"corrupt")
        installed = (self.game / "xinput1_3.dll").read_bytes()
        with self.assertRaisesRegex(ValueError, "Backup checksum"):
            manage.restore(self.game)
        self.assertEqual((self.game / "xinput1_3.dll").read_bytes(), installed)

    def test_wrong_exports_and_tampered_payload_do_not_touch_game(self):
        fixture_dll(self.game / "xinput1_3.dll", ((2, "WrongFunction"), (3, "XInputSetState")))
        with self.assertRaisesRegex(ValueError, "exports differ"):
            manage.install(self.game, self.release)
        self.assertFalse((self.game / ".ff7-nohdr").exists())
        (self.game / "xinput1_3.dll").write_bytes(self.original)
        (self.release / "xinput1_3.dll").write_bytes(b"tampered payload")
        with self.assertRaisesRegex(ValueError, "checksum"):
            manage.install(self.game, self.release)
        self.assertEqual((self.game / "xinput1_3.dll").read_bytes(), self.original)

    def test_local_dxgi_is_not_overwritten(self):
        (self.game / "dxgi.dll").write_bytes(b"other DXGI mod")
        with self.assertRaisesRegex(ValueError, "DXGI proxy"):
            manage.install(self.game, self.release)
        self.assertEqual((self.game / "dxgi.dll").read_bytes(), b"other DXGI mod")


class PEAndProcessTests(unittest.TestCase):
    def test_export_names_and_ordinals_and_truncation(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "fixture.dll"
            fixture_dll(path)
            self.assertEqual(export_layout(path), [{"ordinal": 2, "name": "XInputGetState"}, {"ordinal": 3, "name": "XInputSetState"}])
            path.write_bytes(b"MZ")
            with self.assertRaises(ValueError):
                export_layout(path)

    def test_detects_windows_game_process_on_macos(self):
        with mock.patch.object(manage.subprocess, "check_output", return_value="C:\\Steam\\ff7rebirth_.exe\n"):
            with self.assertRaisesRegex(ValueError, "Close Remake and Rebirth"):
                manage.ensure_closed()


if __name__ == "__main__":
    unittest.main()
