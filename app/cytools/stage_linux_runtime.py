"""Stage a relocatable CPython Linux runtime and the pinned native vision wheel."""
from importlib.metadata import distribution
from pathlib import Path
from shutil import copy2, copytree, ignore_patterns
import sys
import json
from zipfile import ZipFile

DEPENDENCIES = ('jsonschema', 'jsonschema-specifications', 'attrs', 'referencing', 'rpds-py', 'psutil', 'typing-extensions')

def stage(wheel, target, version):
    if sys.platform != 'linux' or sys.version_info < (3, 11):
        raise ValueError('Stage the Linux runtime on Linux with Python 3.11 or later.')
    target.mkdir(parents=True, exist_ok=True)
    (target / 'bin').mkdir(exist_ok=True)
    copy2(Path(sys._base_executable).resolve(), target / 'bin/python3')
    minor = f'python{sys.version_info.major}.{sys.version_info.minor}'
    copytree(Path(sys.base_prefix) / 'lib' / minor, target / 'lib' / minor, dirs_exist_ok=True,
             ignore=ignore_patterns('__pycache__', '*.pyc', 'site-packages', 'dist-packages', 'test', 'tests', 'idlelib', 'tkinter', 'turtledemo', 'ensurepip'))
    packages = target / 'site-packages'
    with ZipFile(wheel) as archive:
        info = f'cytools_core-{version}.dist-info/'
        if 'cytools_core/providers.py' not in archive.namelist() or info + 'METADATA' not in archive.namelist():
            raise ValueError('Expected the pinned native vision wheel.')
        if json.loads(archive.read('cytools_core/native/sdk-integration.json')).get('sdk') != '0.8.0':
            raise ValueError('Expected the CyMCPSDK 0.8.0 integration wheel.')
        notices = packages / 'cytools_core/native/LICENCES'
        for stale in notices.glob('*.txt'):
            if stale.relative_to(packages).as_posix() not in archive.namelist():
                stale.unlink()
        for optional in ('libCyInsightLib.so', 'LICENCES/CyInsightLib-MIT.txt', 'LICENCES/QuickJS-NG-MIT.txt'):
            name = 'cytools_core/native/' + optional
            if name not in archive.namelist():
                (packages / name).unlink(missing_ok=True)
        for name in archive.namelist():
            if name.startswith(('cytools_core/', info)):
                if not (packages / name).resolve().is_relative_to(packages.resolve()):
                    raise ValueError('Invalid wheel path')
                archive.extract(name, packages)
                extracted = packages / name
                if extracted.is_file():
                    extracted.chmod(0o755 if (archive.getinfo(name).external_attr >> 16) & 0o111 else 0o644)
    for dependency in DEPENDENCIES:
        for item in distribution(dependency).files:
            if '..' in item.parts or '__pycache__' in item.parts or item.suffix == '.pyc':
                continue
            source = distribution(dependency).locate_file(item)
            if source.is_file():
                destination = packages / item
                destination.parent.mkdir(parents=True, exist_ok=True)
                copy2(source, destination)
    license = Path('/usr/share/doc') / minor / 'copyright'
    if license.is_file():
        copy2(license, target / 'LICENSE.txt')

if __name__ == '__main__':
    stage(Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3])
