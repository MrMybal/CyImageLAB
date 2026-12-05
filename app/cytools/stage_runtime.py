"""Build the private Windows runtime from a pinned wheel and a compatible CPython environment."""

from importlib.metadata import distribution
import json
from pathlib import Path
from shutil import copy2
from struct import calcsize
from sys import argv, base_prefix, platform, version_info
from zipfile import ZIP_DEFLATED, ZipFile


DEPENDENCIES = ('jsonschema', 'jsonschema-specifications', 'attrs', 'referencing', 'rpds-py', 'psutil',
                'typing-extensions')


def stage(wheel, target, core_version, redistributables):
    if platform != 'win32' or calcsize('P') != 8 or version_info < (3, 11):
        raise ValueError('The CyToolsCore Windows x64 bundle requires 64-bit CPython 3.11 or later.')
    base = Path(base_prefix)
    version = f'{version_info.major}{version_info.minor}'
    dist_info = f'cytools_core-{core_version}.dist-info'
    with ZipFile(wheel) as archive:
        metadata = archive.read(f'{dist_info}/METADATA').decode('utf-8')
        if (f'Version: {core_version}' not in metadata.splitlines() or
                'cytools_core/providers.py' not in archive.namelist()):
            raise ValueError('Expected the CyToolsCore wheel with native vision providers.')
        integration = json.loads(archive.read('cytools_core/native/sdk-integration.json'))
        if integration.get('sdk') != '0.8.0':
            raise ValueError('Expected the CyMCPSDK 0.8.0 integration wheel.')
    target.mkdir(parents=True, exist_ok=True)
    for name in ('python.exe', 'python3.dll', f'python{version}.dll', 'LICENSE.txt'):
        copy2(base / name, target / name)
    for source in base.glob('vcruntime*.dll'):
        copy2(source, target / source.name)
    for source in redistributables:
        copy2(source, target / source.name)
    dlls = target / 'DLLs'
    dlls.mkdir(exist_ok=True)
    for pattern in ('*.pyd', '*.dll'):
        for source in (base / 'DLLs').glob(pattern):
            if not source.name.startswith(('_tkinter', 'tcl', 'tk')):
                copy2(source, dlls / source.name)
    optional = {'site-packages', 'test', 'idlelib', 'tkinter', 'turtledemo', 'venv', 'ensurepip'}
    with ZipFile(target / f'python{version}.zip', 'w', ZIP_DEFLATED) as archive:
        stdlib = base / 'Lib'
        for source in sorted(stdlib.rglob('*.py')):
            path = source.relative_to(stdlib)
            if optional.isdisjoint(path.parts):
                archive.write(source, path.as_posix())
    (target / f'python{version}._pth').write_text(f'python{version}.zip\nDLLs\n.\n', encoding='utf-8')

    packages = target / 'site-packages'
    with ZipFile(wheel) as archive:
        for optional in ('CyInsightLib.dll', 'LICENCES/CyInsightLib-MIT.txt', 'LICENCES/QuickJS-NG-MIT.txt'):
            name = 'cytools_core/native/' + optional
            if name not in archive.namelist():
                (packages / name).unlink(missing_ok=True)
        for name in archive.namelist():
            if name.startswith(('cytools_core/', dist_info + '/')):
                archive.extract(name, packages)
    for requirement in DEPENDENCIES:
        package = distribution(requirement)
        for item in package.files:
            if '..' in item.parts or '__pycache__' in item.parts or item.suffix == '.pyc':
                continue
            source = package.locate_file(item)
            if source.is_file():
                destination = packages / item
                destination.parent.mkdir(parents=True, exist_ok=True)
                copy2(source, destination)


if __name__ == '__main__':
    stage(Path(argv[1]), Path(argv[2]), argv[3], map(Path, argv[4:]))
