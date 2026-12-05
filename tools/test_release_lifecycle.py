"""Exercise GitHub-mode installed and relocated portable updates in an isolated local feed."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--assets', required=True, type=Path)
parser.add_argument('--baseline-stage', required=True, type=Path)
parser.add_argument('--engine', required=True, type=Path)
parser.add_argument('--temp', type=Path)
parser.add_argument('--version', default='0.2.2')
parser.add_argument('--baseline-version', default='0.2.1')
args = parser.parse_args()
version, baseline_version = args.version, args.baseline_version
assets, baseline, engine = args.assets.resolve(), args.baseline_stage.resolve(), args.engine.resolve()
workspace = Path(__file__).resolve().parents[1]
platform = 'win-x64' if os.name == 'nt' else 'linux-x64'
extension = '.exe' if os.name == 'nt' else ''

def extract(path, target):
    with ZipFile(path) as archive:
        for item in archive.infolist():
            assert (target / item.filename).resolve().is_relative_to(target.resolve())
            file = Path(archive.extract(item, target))
            if os.name != 'nt' and file.is_file(): file.chmod(item.external_attr >> 16 & 0o777 or 0o644)

with TemporaryDirectory(prefix='cyimagelab-lifecycle-', dir=args.temp) as temporary:
    root = Path(temporary).resolve()
    def move_owned(source, destination):
        assert source.resolve().is_relative_to(root) and destination.resolve().is_relative_to(root)
        shutil.move(source, destination)
    env = {**os.environ, 'CYI_SANDBOX': str(root/'os'), 'CYI_RELEASES_DIR': str(root/'releases'),
           'CYI_TEST_NO_ELEVATION': '1'}
    def run(file, *arguments, codes=(0,)):
        result = subprocess.run([str(file), *map(str, arguments)], env=env, capture_output=True, text=True,
                                encoding='utf-8', timeout=900)
        assert result.returncode in codes, f'{file.name} {arguments}: {result.returncode}\n{result.stdout}\n{result.stderr}'
        return result
    def cli(file, *arguments, codes=(0,)):
        result = run(file, '--json', *arguments, codes=codes)
        final = [json.loads(line) for line in result.stdout.splitlines() if line.startswith('{')][-1]
        assert final['code'] == result.returncode, final
        return final
    def digest(file): return hashlib.sha256(file.read_bytes()).hexdigest()
    def installed_version(folder): return json.loads((folder/'_cyinstall/app-install.json').read_text())['version']
    manifest = json.loads((workspace/'.cyinstaller/cyinstaller.json').read_text())
    manifest['linux_packages']['deb']['enabled'] = False
    fixture = root/'cyinstaller.json'
    fixture.write_text(json.dumps(manifest), encoding='utf-8')
    base_assets = root/'baseline-assets'
    run(engine, 'release', '--manifest', fixture, '--changelog', workspace/'CHANGELOG.md', '--app-dir', baseline,
        '--version', baseline_version, '--out', base_assets, '--no-websetup')
    installed = root/'installed'
    cli(engine, 'install', '--manifest', fixture, '--payload', base_assets/f'CyImageLab-{baseline_version}-{platform}.zip',
        '--version', baseline_version, '--dir', installed, '--defaults')
    installed_hash = digest(installed/('bin/CyImageLab'+extension))
    copies = [root/'Portable déplacé A', root/'Portable B']
    for index, copy in enumerate(copies):
        extract(base_assets/f'CyImageLab-{baseline_version}-{platform}-portable.zip', copy)
        sentinel = copy/'UserData/config/keep.txt'
        sentinel.parent.mkdir(parents=True, exist_ok=True)
        sentinel.write_text(f'Copy {index}', encoding='utf-8')
    first, other = copies
    other_hash = digest(other/('bin/CyImageLab'+extension))
    feed = root/f'releases/MrMybal/CyImageLAB/v{version}'
    feed.mkdir(parents=True)
    for file in assets.iterdir():
        if file.is_file(): shutil.copy2(file, feed/file.name)
    updater = first/('_cyinstall/cyinstall'+extension)
    cli(updater, 'check', codes=(100,))
    payload_name = f'CyImageLab-{version}-{platform}-portable-payload.zip'
    payload = feed/payload_name
    damaged = bytearray(payload.read_bytes()); damaged[len(damaged)//2] ^= 1; payload.write_bytes(damaged)
    rejected = run(updater, '--json', 'update', '--download-only', codes=(4,))
    assert installed_version(first) == baseline_version
    print('PASS tampered portable payload refused before replacement', flush=True)
    shutil.copy2(assets/payload_name, payload)
    cli(updater, 'update', '--download-only', codes=(102,))
    # Apply the already verified files with the release source unavailable.
    move_owned(root/'releases', root/'releases-offline')
    cli(updater, 'update', '--apply')
    assert installed_version(first) == version
    cli(updater, 'startup'); cli(updater, 'confirm')
    assert (first/'UserData/config/keep.txt').read_text() == 'Copy 0'
    assert installed_version(other) == installed_version(installed) == baseline_version
    assert digest(other/('bin/CyImageLab'+extension)) == other_hash
    assert digest(installed/('bin/CyImageLab'+extension)) == installed_hash
    print('PASS offline prepared portable update, startup/confirm, data and copy isolation', flush=True)
    moved = root/'Portable déplacé une seconde fois'
    move_owned(first, moved)
    updater = moved/('_cyinstall/cyinstall'+extension)
    cli(updater, 'rollback')
    assert installed_version(moved) == baseline_version
    assert (moved/'UserData/config/keep.txt').read_text() == 'Copy 0'
    cli(updater, 'verify')
    print('PASS rollback after second move, preserved data and integrity', flush=True)
    move_owned(root/'releases-offline', root/'releases')
    updater = installed/('_cyinstall/cyinstall'+extension)
    cli(updater, 'update', '--download-only', codes=(102,))
    cli(updater, 'update', '--apply')
    cli(updater, 'startup'); cli(updater, 'confirm'); cli(updater, 'verify')
    assert installed_version(installed) == version and installed_version(other) == baseline_version
    cli(updater, '--yes', 'uninstall')
    print('PASS installed update, healthy startup and independent portable copy', flush=True)
