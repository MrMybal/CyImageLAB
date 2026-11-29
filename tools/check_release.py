"""Check the GitHub-mode release using the Python standard library; never publishes it."""
from hashlib import sha256
from pathlib import Path, PurePosixPath
from zipfile import ZipFile
import json
import sys

root = Path(sys.argv[1]).resolve()
version = sys.argv[2] if len(sys.argv) > 2 else '0.2.1'
manifest = json.loads((root / 'cyinstaller.json').read_text(encoding='utf-8'))
update = json.loads((root / 'update.json').read_text(encoding='utf-8'))
assert manifest['app']['id'] == update['app_id'] == 'mrmybal.cyimagelab'
assert manifest['app']['name'] == 'CyImageLab'
assert manifest['install']['allow_custom_dir'] is True
assert 'default_dir' not in manifest['install'], 'Keep the normal engine defaults and existing parent folders'
assert update['version'] == version
assert set(update['assets']) == {'win-x64', 'linux-x64'}
assert manifest['signing'] == {'mode': 'github'}
assert update['signing'] == {'mode': 'github'}
assert not (root / 'update.json.sig').exists(), 'GitHub mode must not claim a publisher signature'
metadata = update['manifest']
assert metadata['file'] == 'cyinstaller.json'
assert (root / metadata['file']).stat().st_size == metadata['size']
assert sha256((root / metadata['file']).read_bytes()).hexdigest() == metadata['sha256']
listed = {}
for line in (root / 'SHA256SUMS.txt').read_text(encoding='utf-8').splitlines():
    digest, name = line.split('  ', 1)
    assert PurePosixPath(name).name == name
    assert sha256((root / name).read_bytes()).hexdigest() == digest, name
    listed[name] = digest
assert set(listed) == {file.name for file in root.iterdir() if file.is_file() and file.name != 'SHA256SUMS.txt'}
count = 0
for platform in ('win-x64', 'linux-x64'):
    extension = '.exe' if platform.startswith('win') else ''
    roles = ('payload', 'engine', 'setup', 'portable', 'portable_payload')
    if platform == 'linux-x64': roles += ('deb',)
    for role in roles:
        asset = update['assets'][platform][role]
        file = root / asset['file']
        assert file.stat().st_size == asset['size']
        assert sha256(file.read_bytes()).hexdigest() == asset['sha256']
    for suffix in ('', '-portable', '-portable-payload'):
        path = root / f'CyImageLab-{version}-{platform}{suffix}.zip'
        with ZipFile(path) as archive:
            names = archive.namelist()
            assert len(names) == len(set(names)), path.name
            assert archive.testzip() is None, path.name
            for name in names:
                parts = PurePosixPath(name).parts
                assert not name.startswith(('/', '\\')) and '..' not in parts and ':' not in name
                assert not any(part in ('.git', '.CyDocBuild', '.env') for part in parts)
                assert not name.lower().endswith(('.pdb', '.key', '.sqlite', '.sqlite3'))
                assert name != 'bin/CyImageLab-data/config.json', 'Personal configuration in package'
            entry = 'bin/Documentation/DocData/'
            assert json.loads(archive.read(entry + 'manifest.json'))['version'] == version
            assert json.loads(archive.read(entry + 'cydoc-version.json'))['version'] == '0.2.0'
            for required in ('README.md', 'README.fr.md', 'LICENCES/ZXing-Apache-2.0.txt', entry + 'media-graph.js'):
                assert required in names, required
            for executable in ('CyImageLab', 'CyImageLabMCP', 'CyImageLabWorker'):
                name = 'bin/' + executable + extension
                assert name in names
                if platform == 'linux-x64': assert archive.getinfo(name).external_attr >> 16 & 0o111, name
            if platform == 'linux-x64':
                assert archive.getinfo('bin/CyImageLab-data/cytools/runtime/bin/python3').external_attr >> 16 & 0o111
            if suffix == '-portable':
                marker = json.loads(archive.read('_cyinstall/portable.json'))
                receipt = json.loads(archive.read('_cyinstall/app-install.json'))
                assert marker == {'app_id': 'mrmybal.cyimagelab', 'portable_format': 1}
                assert receipt['portable'] and receipt['install_dir'] == '.'
                assert 'CyInstallerUpdate' + extension in names
            count += len(names)
print(f'Checked GitHub mode, both platforms, all asset hashes, checksums, ZIP integrity, offline manuals, portable metadata and {count} archive entries.')
