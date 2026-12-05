"""Build CyToolsCore's pinned platform wheel with the native vision API."""

import argparse
import os
import json
import shutil
import subprocess
import sys
from pathlib import Path
from tempfile import mkdtemp, TemporaryDirectory
from zipfile import ZipFile


CORE_REVISION = 'f135ab2505e396dd08d744d6f9307124d154d46b'
CORE_SDK_REVISION = '721df76c33e49d7d7b05bb55dc388e2b2207184b'
CORE_VERSION = '0.14.1+vision.2'
PATCH = Path(__file__).with_name('cytoolscore-vision.patch').resolve()


def copy_notice(source, destination, origin):
    """Keep both texts when dependencies use a case-insensitively equal name."""
    target = destination / source.name
    existing = next((p for p in destination.iterdir() if p.name.casefold() == target.name.casefold()), None)
    if existing is not None:
        if existing.read_bytes() == source.read_bytes():
            return
        target = destination / (origin + '-' + source.name)
        if any(p.name.casefold() == target.name.casefold() for p in destination.iterdir()):
            raise ValueError('Conflicting dependency license notices.')
    shutil.copy2(source, target)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, required=True, help='CyToolsCore Git checkout')
    parser.add_argument('--core-sdk-source', type=Path, help='SDK Git checkout used internally to build CyToolsCore')
    parser.add_argument('--output', type=Path, required=True, help='Directory for the finished wheel')
    parser.add_argument('--work-dir', type=Path, help='New isolated source/build directory (kept for inspection)')
    parser.add_argument('--without-code-mode', action='store_true', help='Build without the embedded JavaScript VM')
    parser.add_argument('--quickjs-source', type=Path, help='Offline QuickJS-NG source at the SDK pinned revision')
    parser.add_argument('--insight', action='store_true', help='Build optional shared CyInsight instrumentation')
    parser.add_argument('--insight-source', type=Path, help='Offline CyInsightLib 0.1.1 source')
    parser.add_argument('--curl-root', type=Path, help='Native libcurl CMake prefix')
    parser.add_argument('--test', action='store_true', help='Compile and run the portable gateway checks in parallel')
    args = parser.parse_args()
    source, output = args.source.resolve(), args.output.resolve()
    sdk = (args.core_sdk_source or source.parent / 'CyMCPSDK').resolve()
    if not source.is_dir() or not sdk.is_dir():
        parser.error('The CyToolsCore checkout and its native SDK checkout must be available locally.')
    output.mkdir(parents=True, exist_ok=True)
    # Keep the extracted project outside any enclosing Git worktree. Otherwise
    # git apply can silently skip paths relative to that enclosing repository.
    scratch = args.work_dir.resolve() if args.work_dir else Path(mkdtemp(prefix='cytoolscore-vision-build-'))
    if args.work_dir:
        scratch.mkdir(parents=True, exist_ok=False)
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
    with TemporaryDirectory(prefix='cyimagelab-patch-') as patch_cwd:
        subprocess.run(['git', 'apply', '--unsafe-paths', '--directory=' + str(core),
                        '--ignore-space-change', '-'], input=patch, cwd=patch_cwd, check=True)
    if f'version = "{CORE_VERSION}"' not in (core / 'pyproject.toml').read_text(encoding='utf-8'):
        raise RuntimeError('The CyToolsCore vision patch was not applied.')
    sdk_archive = scratch / 'sdk.zip'
    sdk_source = scratch / 'sdk'
    sdk_git = ['git', '-c', f'safe.directory={sdk.as_posix()}', '-C', str(sdk)]
    subprocess.run([*sdk_git, 'archive', '--format=zip', f'--output={sdk_archive}', CORE_SDK_REVISION], check=True)
    with ZipFile(sdk_archive) as bundle:
        for member in bundle.infolist():
            if not (sdk_source / member.filename).resolve().is_relative_to(sdk_source.resolve()):
                raise ValueError('Invalid SDK snapshot path.')
        bundle.extractall(sdk_source)
    env = {**os.environ, 'PYTHONUTF8': '1'}
    env.setdefault('CMAKE_GENERATOR', 'Ninja')
    cmake = shutil.which('cmake')
    if not cmake:
        parser.error('Run in a C++ developer environment with CMake 3.24+ and Ninja on PATH.')
    build, stage = scratch / 'build', scratch / 'install'
    configure = [cmake, '-S', str(core / 'Native'), '-B', str(build), '-DCMAKE_BUILD_TYPE=Release',
                 f'-DCYMCPSDK_SOURCE_DIR={sdk_source.as_posix()}', f'-DCYTOOLS_CYMCP_REVISION={CORE_SDK_REVISION}',
                 '-DCYMCP_BUILD_CODE_MODE=' + ('OFF' if args.without_code_mode else 'ON'),
                 '-DCYMCP_ENABLE_INSIGHT=' + ('ON' if args.insight else 'OFF'),
                 '-DCYTOOLS_BUILD_GATEWAY_TESTS=' + ('ON' if args.test else 'OFF'),
                 f'-DCYTOOLS_GATEWAY_TEST_SOURCE:FILEPATH={(PATCH.parents[1] / "tests/sdk_gateway.cpp").as_posix()}']
    for path, option in ((args.quickjs_source, 'CYMCP_QUICKJS_SOURCE_DIR'),
                         (args.insight_source, 'FETCHCONTENT_SOURCE_DIR_CYINSIGHTLIB'),
                         (args.curl_root, 'CURL_ROOT')):
        if path:
            configure.append(f'-D{option}={path.resolve().as_posix()}')
    subprocess.run(configure, env=env, check=True)
    subprocess.run([cmake, '--build', str(build), '--parallel', '4'], env=env, check=True)
    if args.test:
        subprocess.run([str(Path(cmake).with_name('ctest' + ('.exe' if os.name == 'nt' else ''))),
                        '--test-dir', str(build), '--output-on-failure', '--parallel', '4'], env=env, check=True)
    subprocess.run([cmake, '--install', str(build), '--prefix', str(stage)], env=env, check=True)
    dest = core / 'cytools_core/native'
    dest.mkdir(parents=True, exist_ok=True)
    suffix = '.dll' if os.name == 'nt' else '.so'
    prefix = '' if os.name == 'nt' else 'lib'
    for name in (prefix + 'cytools_communication' + suffix, prefix + 'CyInsightLib' + suffix):
        source_file = stage / ('bin' if os.name == 'nt' else 'lib') / name
        if source_file.is_file():
            shutil.copy2(source_file, dest / name)
    native_cli = 'cytools-native' + ('.exe' if os.name == 'nt' else '')
    shutil.copy2(stage / 'bin' / native_cli, dest / native_cli)
    notices = dest / 'LICENCES'
    notices.mkdir(exist_ok=True)
    for origin, folder in (('CyToolsCore', core / 'LICENCES'), ('CyMCPSDK', stage / 'share/CyMCPSDK/licenses')):
        for notice in folder.glob('*.txt'):
            copy_notice(notice, notices, origin)
    # Included in the wheel for staging checks; never trust an older vision wheel.
    (dest / 'sdk-integration.json').write_text(json.dumps({
        'sdk': '0.8.0', 'revision': CORE_SDK_REVISION, 'codeMode': not args.without_code_mode,
        'insight': args.insight}, indent=2) + '\n', encoding='utf-8')
    project = core / 'pyproject.toml'
    project.write_text(project.read_text(encoding='utf-8').replace('"native/*.dll",', '"native/*.json", "native/*.dll",'),
                       encoding='utf-8')
    subprocess.run([sys.executable, '-B', '-m', 'build', '--wheel', '--no-isolation', '--outdir', str(output),
                    str(core)], env=env, check=True)


if __name__ == '__main__':
    main()
