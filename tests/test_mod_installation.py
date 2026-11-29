"""Installation transaction tests use synthetic, non-executable mod fixtures."""
import hashlib
import json
from pathlib import Path
from unittest import mock
import unittest

from scripts import configuration, manage
from scripts.profiles import GAMES
import test_installer as fixtures


def synthetic_config(game):
    # The configuration deliberately contains no downloaded game shader hashes.
    text = '[General]\nGTAmountGroups={}\nComment=100% synthetic\n'.format(len(GAMES[game]['keys']))
    for index, name in enumerate(GAMES[game]['keys']):
        text += (f'[GTGroup{index}]\nName={name}\nToggleKey={index + 1}\nIsActiveAtStartup=False\n'
                 f'[GTGroup{index}_PixelShaders]\nAmountHashes=1\nShaderHash0={index + 42}\n')
    return text.encode()


class ModInstallerTests(fixtures.InstallerTests):
    def setUp(self):
        super().setUp()
        self.metadata['format_version'] = 2
        self.write_metadata()
        self.mod = self.game.parent / 'downloaded-mod'
        self.mod.mkdir()
        self.reshade, self.addon = b'synthetic ReShade fixture', b'synthetic addon fixture'
        (self.mod / 'dxgi.dll').write_bytes(self.reshade)
        (self.mod / 'ShaderToggler.addon64').write_bytes(self.addon)
        (self.mod / 'ShaderToggler.ini').write_bytes(synthetic_config('rebirth'))
        patch = mock.patch.object(manage, 'RESHADE_SHA256', hashlib.sha256(self.reshade).hexdigest())
        patch.start()
        self.addCleanup(patch.stop)
        for game in GAMES:
            patch = mock.patch.dict(GAMES[game], addon_sha256=hashlib.sha256(self.addon).hexdigest())
            patch.start()
            self.addCleanup(patch.stop)

    def write_metadata(self):
        (self.release / 'build-info.json').write_text(json.dumps(self.metadata))

    def install_mod(self, **kwargs):
        return manage.install(self.game, self.release, mod_dir=self.mod, **kwargs)

    def test_full_install_and_restore_retains_edited_preferences(self):
        (self.game / 'dxgi.dll').write_bytes(self.reshade)
        old_overlay = b'[INPUT]\nKeyOverlay=36,0,0,0\n[OTHER]\nKeep=100%\n'
        (self.game / 'ReShade.ini').write_bytes(old_overlay)
        info = self.install_mod()
        self.assertFalse((self.game / 'dxgi.dll').exists())
        self.assertEqual((self.game / 'ReShade64.dll').read_bytes(), self.reshade)
        self.assertEqual((self.game / 'FFVIIHook/xinput1_3.dll').read_bytes(), self.original)
        _, parsed = configuration.parse((self.game / 'ShaderToggler.ini').read_bytes())
        self.assertEqual(parsed['GTGroup0']['togglekey'], '1962934272')
        self.assertEqual(parsed['GTGroup0_PixelShaders']['shaderhash0'], '42')
        self.assertIn(b'KeyOverlay=119,0,0,0', (self.game / 'ReShade.ini').read_bytes())
        self.assertIn(b'Keep=100%', (self.game / 'ReShade.ini').read_bytes())
        edited = b'[USER]\nPreference=edited after playing\n'
        (self.game / 'ShaderToggler.ini').write_bytes(edited)
        manage.restore(self.game)
        self.assertEqual((self.game / 'xinput1_3.dll').read_bytes(), self.original)
        self.assertEqual((self.game / 'dxgi.dll').read_bytes(), self.reshade)
        self.assertEqual((self.game / 'ReShade.ini').read_bytes(), old_overlay)
        for name in ('ReShade64.dll', 'ShaderToggler.addon64', 'ShaderToggler.ini'):
            self.assertFalse((self.game / name).exists())
        self.assertEqual((self.game / '.ff7-nohdr' / info['backup'] / 'after-use/ShaderToggler.ini').read_bytes(), edited)

    def test_dry_run_changes_no_game_or_downloaded_files(self):
        before = {p.relative_to(self.game): p.read_bytes() for p in self.game.rglob('*') if p.is_file()}
        source_config = (self.mod / 'ShaderToggler.ini').read_bytes()
        self.install_mod(dry_run=True)
        self.assertEqual(before, {p.relative_to(self.game): p.read_bytes() for p in self.game.rglob('*') if p.is_file()})
        self.assertEqual((self.mod / 'ShaderToggler.ini').read_bytes(), source_config)
        self.assertFalse((self.game / '.ff7-nohdr').exists())

    def test_wrong_dependency_rejected_before_game_changes(self):
        for name, message in (('dxgi.dll', 'Unsupported ReShade'), ('ShaderToggler.addon64', 'tested game profile')):
            with self.subTest(name=name):
                path = self.mod / name
                original = path.read_bytes()
                path.write_bytes(b'wrong version')
                with self.assertRaisesRegex(ValueError, message):
                    self.install_mod()
                self.assertEqual((self.game / 'xinput1_3.dll').read_bytes(), self.original)
                self.assertFalse((self.game / '.ff7-nohdr').exists())
                path.write_bytes(original)

    def test_late_write_failure_restores_original_mods_and_config(self):
        (self.game / 'dxgi.dll').write_bytes(self.reshade)
        old_ini = b'[INPUT]\nKeyOverlay=36,0,0,0\n'
        (self.game / 'ReShade.ini').write_bytes(old_ini)
        real_copy = manage.atomic_copy

        def fail_once(source, target):
            if target == self.game / 'ReShade.ini' and source != old_ini and isinstance(source, bytes):
                raise OSError('late write failed')
            real_copy(source, target)

        with mock.patch.object(manage, 'atomic_copy', side_effect=fail_once):
            with self.assertRaisesRegex(OSError, 'late write failed'):
                self.install_mod()
        self.assertEqual((self.game / 'xinput1_3.dll').read_bytes(), self.original)
        self.assertEqual((self.game / 'dxgi.dll').read_bytes(), self.reshade)
        self.assertEqual((self.game / 'ReShade.ini').read_bytes(), old_ini)
        for name in ('FFVIIHook/xinput1_3.dll', 'ReShade64.dll', 'ShaderToggler.addon64', 'ShaderToggler.ini', '.ff7-nohdr/state.json'):
            self.assertFalse((self.game / name).exists())

    def test_modified_addon_blocks_restore_before_other_files_change(self):
        self.install_mod()
        installed = (self.game / 'xinput1_3.dll').read_bytes()
        (self.game / 'ShaderToggler.addon64').write_bytes(b'new add-on')
        with self.assertRaisesRegex(ValueError, 'has changed'):
            manage.restore(self.game)
        self.assertEqual((self.game / 'xinput1_3.dll').read_bytes(), installed)

    def test_keep_hotkeys_accepts_custom_configuration(self):
        custom = b'[General]\nGTAmountGroups=0\n'
        (self.mod / 'ShaderToggler.ini').write_bytes(custom)
        self.install_mod(keep_hotkeys=True)
        self.assertEqual((self.game / 'ShaderToggler.ini').read_bytes(), custom)

    def test_unknown_group_rejected_without_changes(self):
        (self.mod / 'ShaderToggler.ini').write_bytes(b'[General]\nGTAmountGroups=0\n')
        with self.assertRaisesRegex(ValueError, '--keep-hotkeys'):
            self.install_mod()
        self.assertFalse((self.game / '.ff7-nohdr').exists())

    def test_remake_selects_its_own_payload_and_profile(self):
        (self.game / 'ff7rebirth_.exe').rename(self.game / 'ff7remake_.exe')
        with self.assertRaisesRegex(ValueError, 'wrong game'):
            self.install_mod()
        self.metadata['game'] = 'ff7remake'
        self.write_metadata()
        (self.mod / 'ShaderToggler.ini').write_bytes(synthetic_config('remake'))
        self.install_mod()
        _, parsed = configuration.parse((self.game / 'ShaderToggler.ini').read_bytes())
        groups = {parsed[s].get('name'): parsed[s] for s in parsed.sections() if parsed[s].get('name')}
        self.assertEqual(groups['HIT FX (SMOKE)']['togglekey'], '1946157056')
        self.assertEqual(groups['HUD']['togglekey'], '1962934272')
        manage.restore(self.game)
        self.assertEqual((self.game / 'xinput1_3.dll').read_bytes(), self.original)

    def test_symlink_destination_rejected(self):
        target = self.game.parent / 'outside'
        target.write_bytes(b'unrelated file')
        (self.game / 'ReShade64.dll').symlink_to(target)
        with self.assertRaisesRegex(ValueError, 'symbolic link'):
            self.install_mod()
        self.assertEqual(target.read_bytes(), b'unrelated file')

    def test_legacy_installation_record_is_restored(self):
        info = manage.install(self.game, self.release)
        info['format_version'] = 1
        info.pop('game_id')
        (self.game / '.ff7-nohdr/state.json').write_text(json.dumps(info))
        manage.restore(self.game)
        self.assertEqual((self.game / 'xinput1_3.dll').read_bytes(), self.original)

    def test_backup_escape_rejected_before_restore(self):
        self.install_mod()
        path = self.game / '.ff7-nohdr/state.json'
        data = json.loads(path.read_text())
        data['backup'] = '../../outside'
        path.write_text(json.dumps(data))
        installed = (self.game / 'xinput1_3.dll').read_bytes()
        with self.assertRaisesRegex(ValueError, 'outside'):
            manage.restore(self.game)
        self.assertEqual((self.game / 'xinput1_3.dll').read_bytes(), installed)


class ConfigurationTests(unittest.TestCase):
    def test_hotkeys_preserve_all_other_data_and_line_endings(self):
        raw = synthetic_config('rebirth').replace(b'\n', b'\r\n')
        result = configuration.shader_hotkeys(raw, 'rebirth')
        self.assertEqual(result.count(b'\n'), result.count(b'\r\n'))
        _, before = configuration.parse(raw)
        _, after = configuration.parse(result)
        for section in before.sections():
            for key, value in before[section].items():
                if key != 'togglekey':
                    self.assertEqual(after[section][key], value)

    def test_duplicate_keys_rejected(self):
        raw = synthetic_config('rebirth').replace(b'ToggleKey=1\n', b'ToggleKey=1\nToggleKey=2\n')
        with self.assertRaisesRegex(ValueError, 'valid UTF-8 INI'):
            configuration.shader_hotkeys(raw, 'rebirth')

    def test_overlay_key_preserves_presets_and_percent_values(self):
        raw = b'PresetPath=C:\\Presets\\100%.ini\n[INPUT]\nKeyOverlay=36,0,0,0\n'
        # Root keys are not a valid INI section; normal ReShade files use GENERAL.
        raw = b'[GENERAL]\n' + raw
        result = configuration.reshade_hotkey(raw)
        self.assertIn(b'PresetPath=C:\\Presets\\100%.ini', result)
        self.assertIn(b'KeyOverlay=119,0,0,0', result)
        self.assertIn(b'TutorialProgress=4', result)


if __name__ == '__main__':
    unittest.main()
