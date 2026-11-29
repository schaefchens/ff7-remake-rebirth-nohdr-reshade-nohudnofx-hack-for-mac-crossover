#!/usr/bin/env python3
"""Run an isolated ReShade rendering probe using separately supplied dependencies."""
import argparse
from datetime import datetime
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from scripts.manage import sha
from scripts.profiles import GAMES, RESHADE_SHA256


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game', required=True, choices=GAMES)
    parser.add_argument('--bottle', required=True)
    parser.add_argument('--mod-dir', type=Path, required=True)
    parser.add_argument('--crossover', type=Path, default=Path.home() / 'Applications/CrossOver.app')
    parser.add_argument('--output', type=Path, help='Logs only; defaults to build/runtime/<game>/<timestamp>')
    args = parser.parse_args()
    wine = args.crossover / 'Contents/SharedSupport/CrossOver/bin/wine'
    mod = args.mod_dir.expanduser().resolve()
    reshade = mod / 'ReShade64.dll'
    if not reshade.is_file():
        reshade = mod / 'dxgi.dll'
    addon = mod / 'ShaderToggler.addon64'
    if not wine.is_file():
        parser.error('Use --crossover with your CrossOver.app path')
    if not reshade.is_file() or sha(reshade) != RESHADE_SHA256:
        parser.error('The exact supported ReShade DLL is required; see docs/COMPATIBILITY.md')
    if not addon.is_file() or sha(addon) != GAMES[args.game]['addon_sha256']:
        parser.error('The supported game-specific ShaderToggler add-on is required')
    output = (args.output or ROOT / 'build/runtime' / args.game / datetime.now().strftime('%Y%m%d-%H%M%S-%f')).resolve()
    output.mkdir(parents=True, exist_ok=False)
    with tempfile.TemporaryDirectory(prefix='ff7-render-', dir='/private/tmp') as temporary:
        work = Path(temporary)
        (work / 'FFVIIHook').mkdir()
        definition = work / 'original.def'
        definition.write_text('LIBRARY xinput1_3.dll\nEXPORTS\n XInputGetState @2\n XInputSetState @3\n')
        cc = 'x86_64-w64-mingw32-gcc'
        flags = ['-O2', '-Wall', '-Wextra', '-Werror', '-Wno-misleading-indentation', '-static-libgcc']
        subprocess.run([cc, '-shared', *flags, '-o', str(work / 'FFVIIHook/xinput1_3.dll'),
                        str(ROOT / 'tests/smoke_original.c'), str(definition)], check=True)
        subprocess.run([sys.executable, str(ROOT / 'build.py'), '--game', args.game,
                        '--ffviihook', str(work / 'FFVIIHook/xinput1_3.dll'), '--output', str(work)], check=True)
        library = work / 'xinput.a'
        subprocess.run(['x86_64-w64-mingw32-dlltool', '-d', str(definition), '-l', str(library)], check=True)
        source = 'd3d11_reload_stress.c' if args.game == 'remake' else 'd3d12_render_probe.c'
        executable = work / 'render_test.exe'
        subprocess.run([cc, *flags, '-o', str(executable), str(ROOT / 'tests' / source), str(library),
                        '-ld3d11' if args.game == 'remake' else '-ld3d12',
                        '-ld3dcompiler', '-ldxgi', '-ldxguid', '-luuid'], check=True)
        shutil.copy2(reshade, work / 'ReShade64.dll')
        shutil.copy2(addon, work / addon.name)
        shutil.copy2(ROOT / 'profiles/ReShade.ini', work / 'ReShade.ini')
        # Remake writes a synthetic group matching its own probe shader. Rebirth
        # only exercises rendering/cleanup and needs no downloaded game hashes.
        (work / 'ShaderToggler.ini').write_text('[General]\nGTAmountGroups=0\n')
        windows = 'Z:' + str(executable).replace('/', '\\')
        command = [str(wine), '--bottle', args.bottle, '--no-update', '--debugmsg=-all',
                   '--dll', 'xinput1_3=n,b', '--env', f'{args.game.upper()}_HDR_LOG=Z:{work}/probe.log',
                   '--cx-app', windows]
        result = None
        try:
            with (output / 'stdout.log').open('w') as stream:
                result = subprocess.run(command, cwd=work, stdout=stream, stderr=subprocess.STDOUT, timeout=150)
        finally:
            for name in ('probe.log', 'ReShade.log'):
                if (work / name).is_file():
                    shutil.copy2(work / name, output / name)
            (output / 'result.json').write_text(json.dumps({
                'game': args.game, 'exit_code': result.returncode if result else None,
                'loader_sha256': sha(work / 'xinput1_3.dll'),
                'reshade_sha256': sha(reshade), 'addon_sha256': sha(addon),
            }, indent=2) + '\n')
        print((output / 'stdout.log').read_text())
        print(f'Logs: {output}')
        if result.returncode:
            raise SystemExit(result.returncode)
        print('PASS: isolated rendering probe; this does not establish game stability')


if __name__ == '__main__':
    main()
