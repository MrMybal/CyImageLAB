"""Test the explicit offline migration from the published Windows Ed25519 installation."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import time
from tempfile import TemporaryDirectory

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--legacy-setup', required=True, type=Path)
parser.add_argument('--assets', required=True, type=Path)
parser.add_argument('--temp', type=Path)
parser.add_argument('--version', default='0.2.2')
args = parser.parse_args()
if os.name != 'nt': parser.error('The published 0.1.0 installer targets Windows.')
assets = args.assets.resolve()
with TemporaryDirectory(prefix='cyimagelab-migration-', dir=args.temp) as temporary:
    root = Path(temporary).resolve()
    local = root/'os/LocalAppData'
    env = {**os.environ, 'CYI_SANDBOX': str(root/'os'), 'LOCALAPPDATA': str(local),
           'CYI_RELEASES_DIR': str(root/'releases'), 'CYI_TEST_NO_ELEVATION': '1'}
    def run(file, *arguments):
        return subprocess.run([str(file), *map(str, arguments)], env=env, capture_output=True, text=True,
                              encoding='utf-8', timeout=180, creationflags=subprocess.CREATE_NO_WINDOW)
    def success(file, *arguments):
        result = run(file, *arguments)
        assert result.returncode == 0, (result.returncode, result.stdout, result.stderr)
        return result
    success(args.legacy_setup.resolve(), '--silent')
    installed = local/'Programs/CyImageLab'
    old_manifest = json.loads((installed/'_cyinstall/cyinstaller.json').read_text())
    assert old_manifest['signing']['publisher_key'].startswith('ed25519:')
    profile = local/'CyImageLab'
    profile.mkdir(parents=True, exist_ok=True)
    config = profile/'config.json'
    config.write_text(json.dumps({'language':'fr','setup_done':True,'model_profiles':[]}),encoding='utf-8')
    sentinel = profile/'retained-case.cycase'
    sentinel.write_text('Migration test evidence',encoding='utf-8')
    feed = root/f'releases/MrMybal/CyImageLAB/v{args.version}'
    feed.mkdir(parents=True)
    for file in assets.iterdir():
        if file.is_file(): shutil.copy2(file, feed/file.name)
    engine = installed/'_cyinstall/cyinstall.exe'
    refused = run(engine, '--json', 'update')
    assert refused.returncode != 0 and any(word in refused.stdout.lower() for word in ('sig','trust','key'))
    assert json.loads((installed/'_cyinstall/app-install.json').read_text())['version'] == '0.1.0'
    print('PASS legacy Ed25519 installation refuses the ordinary GitHub-mode update',flush=True)
    # The following handoff uses the offline setup, with the synthetic update feed removed.
    env.pop('CYI_RELEASES_DIR')
    success(engine, '--json', '--yes', 'uninstall')
    deadline = time.monotonic() + 15
    while installed.exists() and time.monotonic() < deadline:
        time.sleep(0.1)
    assert not installed.exists(), 'Wait for the legacy uninstaller to release its installation directory'
    # Let Windows finish closing the relocated legacy uninstall process before starting its replacement.
    time.sleep(1)
    assert sentinel.read_text() == 'Migration test evidence' and json.loads(config.read_text())['language'] == 'fr'
    success(assets/f'CyImageLab-{args.version}-win-x64-setup.exe', '--silent')
    assert json.loads((installed/'_cyinstall/cyinstaller.json').read_text())['signing'] == {'mode':'github'}
    assert json.loads((installed/'_cyinstall/app-install.json').read_text())['version'] == args.version
    success(installed/'bin/CyImageLab.exe', '--smoke-test')
    assert sentinel.read_text() == 'Migration test evidence' and json.loads(config.read_text())['language'] == 'fr'
    success(engine, '--json', 'verify')
    success(engine, '--json', '--yes', 'uninstall')
    assert sentinel.exists() and config.exists()
    print('PASS standard uninstall/reinstall, settings, evidence, healthy startup and retained data',flush=True)
