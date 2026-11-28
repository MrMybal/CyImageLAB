"""Copy ZXing sources with relative diagnostic filenames for a distributable build.

Algorithms and API are unchanged. #line prevents __FILE__ in ZXing diagnostics
from embedding the local dependency checkout path in the linked application.
"""
from pathlib import Path
from shutil import copytree
import sys

source, target = (Path(value).resolve() for value in sys.argv[1:3])
if target.exists():
    raise SystemExit('Use a new output directory for the prepared source copy.')
copytree(source, target, ignore=lambda directory, names: [name for name in names if name in ('.git', '__pycache__')])
for file in target.rglob('*'):
    if file.is_file() and file.suffix in ('.h', '.hpp', '.cpp', '.cc', '.cxx'):
        relative = file.relative_to(target).as_posix()
        data = file.read_bytes()
        file.write_bytes(f'#line 1 "zxing/{relative}"\n'.encode() + data)
print('Prepared ZXing with relative source diagnostics.')
