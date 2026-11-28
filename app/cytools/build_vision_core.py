"""Build CyToolsCore's pinned platform wheel with the native vision API."""

import argparse
import os
import subprocess
import sys
from pathlib import Path
from tempfile import mkdtemp
from zipfile import ZipFile


CORE_REVISION = 'f135ab2505e396dd08d744d6f9307124d154d46b'
CORE_SDK_REVISION = 'e562c731a146d599e3404718ea8414bb5b96b66d'
PATCH = Path(__file__).with_name('cytoolscore-vision.patch').resolve()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, required=True, help='CyToolsCore Git checkout')
    parser.add_argument('--core-sdk-source', type=Path, help='SDK Git checkout used internally to build CyToolsCore')
    parser.add_argument('--output', type=Path, required=True, help='Directory for the finished wheel')
    args = parser.parse_args()
    source, output = args.source.resolve(), args.output.resolve()
    sdk = (args.core_sdk_source or source.parent / 'CyMCPSDK').resolve()
    if not source.is_dir() or not sdk.is_dir():
        parser.error('The CyToolsCore checkout and its native SDK checkout must be available locally.')
    output.mkdir(parents=True, exist_ok=True)
    # Keep the extracted project outside any enclosing Git worktree. Otherwise
    # git apply can silently skip paths relative to that enclosing repository.
    scratch = Path(mkdtemp(prefix='cytoolscore-vision-build-'))
    archive = scratch / 'source.zip'
    core = scratch / 'source'
    git = ['git', '-c', f'safe.directory={source.as_posix()}', '-C', str(source)]
    subprocess.run([*git, 'archive', '--format=zip', f'--output={archive}', CORE_REVISION], check=True)
    with ZipFile(archive) as bundle:
        for member in bundle.infolist():
            if not (core / member.filename).resolve().is_relative_to(core.resolve()):
                raise ValueError('Invalid path in the CyToolsCore snapshot.')
        bundle.extractall(core)
    patch = PATCH.read_bytes().replace(b'\r\n', b'\n')
    subprocess.run(['git', 'apply', '--ignore-space-change', '-'], input=patch, cwd=core, check=True)
    if 'version = "0.14.1+vision.1"' not in (core / 'pyproject.toml').read_text(encoding='utf-8'):
        raise RuntimeError('The CyToolsCore vision patch was not applied.')
    env = {**os.environ, 'PYTHONUTF8': '1'}
    env.setdefault('CMAKE_GENERATOR', 'Ninja')
    subprocess.run([sys.executable, '-B', str(core / 'scripts/build_native.py'), '--cymcp-source', str(sdk),
                    '--cymcp-revision', CORE_SDK_REVISION], env=env, check=True)
    subprocess.run([sys.executable, '-B', '-m', 'build', '--wheel', '--no-isolation', '--outdir', str(output),
                    str(core)], env=env, check=True)


if __name__ == '__main__':
    main()
