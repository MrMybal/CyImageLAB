"""Install and relocate real Linux release packages in an isolated test directory."""
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import argparse
import json
import os
import shutil
import subprocess
import sys

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--assets', type=Path, required=True)
parser.add_argument('--test-executable', type=Path, required=True)
parser.add_argument('--temp', type=Path)
parser.add_argument('--version', default='0.2.2')
args = parser.parse_args()
assets, test = args.assets.resolve(), args.test_executable.resolve()
workspace = Path(__file__).resolve().parents[1]

with TemporaryDirectory(prefix='cyimagelab-release-', dir=args.temp) as temporary:
    root = Path(temporary)
    for directory in ('tmp', 'home', 'config', 'data', 'cache', 'sandbox'):
        (root / directory).mkdir()
    env = {**os.environ, 'TMPDIR': str(root / 'tmp'), 'HOME': str(root / 'home'),
           'XDG_CONFIG_HOME': str(root / 'config'), 'XDG_DATA_HOME': str(root / 'data'),
           'XDG_CACHE_HOME': str(root / 'cache'), 'CYI_SANDBOX': str(root / 'sandbox'),
           'CYI_TEST_NO_ELEVATION': '1', 'SDL_VIDEODRIVER': 'offscreen', 'LIBGL_ALWAYS_SOFTWARE': '1'}

    def run(*command, timeout=900):
        result = subprocess.run([str(item) for item in command], env=env, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
        if result.returncode:
            raise RuntimeError(f'{Path(str(command[0])).name} failed ({result.returncode}):\n{result.stdout}')
        return result.stdout

    def engine(executable, *command):
        output = run(executable, '--json', *command)
        results = [json.loads(line) for line in output.splitlines() if line.startswith('{')]
        final = next(item for item in reversed(results) if item.get('type') == 'result')
        assert final['code'] == 0, final
        print('PASS', ' '.join(command), flush=True)

    installed = root / 'installed'
    run(assets / f'CyImageLab-{args.version}-linux-x64-setup.run', '--json', '--silent', '--dir', installed)
    assert run(installed / 'bin/CyImageLab', '--version').strip() == f'CyImageLab {args.version}'
    shortcuts = list((root / 'sandbox').rglob('*.desktop'))
    assert len(shortcuts) == 1 and 'bin/CyImageLab' in shortcuts[0].read_text(), 'Missing desktop shortcut'
    print('PASS silent offline setup, version and desktop shortcut', flush=True)
    updater = installed / '_cyinstall/cyinstall'
    engine(updater, 'verify')
    run(test, installed / 'bin/CyImageLab')
    print('PASS installed application renders and closes', flush=True)
    run(sys.executable, workspace / 'app/tests/mcp_fixture.py', installed / 'bin/CyImageLabMCP', '--default-only', timeout=180)
    print('PASS installed MCP runtime', flush=True)
    sentinel = root / 'sandbox/home/.config/CyImageLab/keep.txt'
    sentinel.parent.mkdir(parents=True, exist_ok=True)
    sentinel.write_text('Preserve user settings')
    engine(updater, '--yes', 'uninstall')
    assert sentinel.read_text() == 'Preserve user settings'
    print('PASS uninstall preserves user data', flush=True)

    portable = root / 'portable-original'
    with ZipFile(assets / f'CyImageLab-{args.version}-linux-x64-portable.zip') as archive:
        for item in archive.infolist():
            assert (portable / item.filename).resolve().is_relative_to(portable.resolve())
            destination = Path(archive.extract(item, portable))
            if destination.is_file():
                destination.chmod((item.external_attr >> 16) & 0o777 or 0o644)
    moved = root / 'Copie portable déplacée'
    shutil.move(portable, moved)
    updater = moved / '_cyinstall/cyinstall'
    engine(updater, 'verify')
    run(test, moved / 'bin/CyImageLab')
    print('PASS relocated portable application renders and closes', flush=True)
    run(sys.executable, workspace / 'app/tests/mcp_fixture.py', moved / 'bin/CyImageLabMCP', '--default-only', '--native-profile', timeout=180)
    assert (moved / 'UserData/data/CyToolsCore').is_dir()
    print('PASS relocated portable MCP and local UserData', flush=True)
    engine(updater, 'verify')
    print('Linux release acceptance complete.', flush=True)
