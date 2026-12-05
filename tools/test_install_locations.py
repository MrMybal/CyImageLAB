"""Exercise real setups at default/custom locations without touching an existing installation."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--assets', required=True, type=Path)
parser.add_argument('--previous-assets', required=True, type=Path)
parser.add_argument('--temp', type=Path)
parser.add_argument('--version', default='0.2.2')
parser.add_argument('--previous-version', default='0.2.1')
args = parser.parse_args()
assets, previous = args.assets.resolve(), args.previous_assets.resolve()
windows = os.name == 'nt'
platform, extension = ('win-x64', '.exe') if windows else ('linux-x64', '')
filename = f'CyImageLab-{args.version}-{platform}-setup' + ('.exe' if windows else '.run')
previous_filename = f'CyImageLab-{args.previous_version}-{platform}-setup' + ('.exe' if windows else '.run')
parts = list(map(int, args.version.split('.')))
future_version = '.'.join(map(str, [*parts[:-1], parts[-1] + 1]))

with TemporaryDirectory(prefix='locations-', dir=args.temp) as temporary:
    root = Path(temporary).resolve()
    for scenario in ('default', 'custom', 'existing'):
        case = root/scenario
        sandbox = case/'os'
        local = sandbox/'LocalAppData'
        home = sandbox/'home'
        env = {**os.environ, 'CYI_SANDBOX':str(sandbox), 'CYI_TEST_NO_ELEVATION':'1',
               'LOCALAPPDATA':str(local), 'HOME':str(home), 'XDG_CONFIG_HOME':str(home/'.config'),
               'XDG_DATA_HOME':str(home/'.local/share'), 'XDG_CACHE_HOME':str(home/'.cache'),
               'SDL_VIDEODRIVER':'offscreen', 'LIBGL_ALWAYS_SOFTWARE':'1'}
        env.pop('CYI_RELEASES_DIR', None)
        default = local/'Programs/CyImageLab' if windows else home/'.local/opt/CyImageLab'
        installed = default if scenario == 'default' else case/'Chosen location/CyImageLab'
        profile = local/'CyImageLab' if windows else home/'.config/CyImageLab'
        profile.mkdir(parents=True)
        sentinel = profile/'keep.txt'
        sentinel.write_text('Preserve settings and evidence', encoding='utf-8')
        (profile/'config.json').write_text(json.dumps({'setup_done':True,'model_profiles':[],'language':'en'}))
        def run(file, *arguments, expected=(0,), process_env=None):
            options = {'creationflags':subprocess.CREATE_NO_WINDOW} if windows else {}
            if windows:
                startup = subprocess.STARTUPINFO()
                startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
                startup.wShowWindow = subprocess.SW_HIDE
                options['startupinfo'] = startup
            try:
                result = subprocess.run([str(file), *map(str,arguments)], env=process_env or env,
                    stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding='utf-8', timeout=900, **options)
            except subprocess.TimeoutExpired as error:
                print((error.stdout or b'')[-4000:], (error.stderr or b'')[-1000:], flush=True)
                raise
            assert result.returncode in expected, (scenario,arguments,result.returncode,result.stdout,result.stderr)
            return result
        def cli(*arguments, expected=(0,), process_env=None):
            result = run(engine,'--json',*arguments,expected=expected,process_env=process_env)
            final = [json.loads(line) for line in result.stdout.splitlines() if line.startswith('{')][-1]
            assert final['code'] == result.returncode, final
            return final
        setup_args = ['--silent'] + ([] if scenario == 'default' else ['--dir',str(installed)])
        run(previous/previous_filename if scenario == 'existing' else assets/filename, *setup_args)
        engine = installed/('_cyinstall/cyinstall'+extension)
        app = installed/('bin/CyImageLab'+extension)
        try:
            assert installed.name == 'CyImageLab' and engine.is_file()
            if scenario == 'existing':
                # The newer setup updates in place; a healthy same-version setup reports 18.
                run(assets/filename, '--silent', expected=(18,) if args.previous_version == args.version else (0,))
            marker = json.loads((installed/'_cyinstall/app-install.json').read_text(encoding='utf-8'))
            assert Path(marker['install_dir']).resolve() == installed.resolve()
            assert marker['version'] == args.version
            manifest = json.loads((installed/'_cyinstall/cyinstaller.json').read_text(encoding='utf-8'))
            assert manifest['app']['name'] == 'CyImageLab' and manifest['signing'] == {'mode':'github'}
            if windows:
                import winreg
                key = r'Software\CyInstaller-Sandbox\HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\mrmybal.cyimagelab'
                with winreg.OpenKey(winreg.HKEY_CURRENT_USER,key,0,winreg.KEY_READ|winreg.KEY_WOW64_64KEY) as handle:
                    assert winreg.QueryValueEx(handle,'DisplayName')[0] == 'CyImageLab'
                    assert Path(winreg.QueryValueEx(handle,'InstallLocation')[0]).resolve() == installed.resolve()
                links = list(sandbox.rglob('CyImageLab.lnk'))
                assert len(links) == 1
                command = '(New-Object -ComObject WScript.Shell).CreateShortcut($env:CYIMAGELAB_TEST_LINK).TargetPath'
                link = run('powershell.exe','-NoProfile','-Command',command,
                           process_env={**env,'CYIMAGELAB_TEST_LINK':str(links[0])}).stdout.strip()
                assert Path(link).resolve() == app.resolve()
            else:
                links = list(sandbox.rglob('*.desktop'))
                assert len(links) == 1
                text = links[0].read_text()
                assert 'Name=CyImageLab\n' in text and str(app) in text
            cli('verify')
            run(app,'--smoke-test')
            print('PASS',scenario,'installation, shortcut/name and application startup',flush=True)
            # Only this isolated feed advertises a test version to exercise file replacement.
            # Published binaries keep their real version; the future version exists only in this test feed.
            feed = case/f'releases/MrMybal/CyImageLAB/v{future_version}'
            feed.mkdir(parents=True)
            for file in assets.iterdir():
                if file.is_file(): shutil.copy2(file,feed/file.name)
            metadata = json.loads((feed/'update.json').read_text(encoding='utf-8'))
            metadata['version'] = future_version
            (feed/'update.json').write_text(json.dumps(metadata),encoding='utf-8')
            update_env = {**env,'CYI_RELEASES_DIR':str(case/'releases')}
            cli('update','--version',future_version,'--download-only',expected=(102,),process_env=update_env)
            cli('update','--version',future_version,'--apply',process_env=update_env)
            cli('startup'); cli('confirm'); cli('verify')
            assert Path(json.loads((installed/'_cyinstall/app-install.json').read_text())['install_dir']).resolve() == installed.resolve()
            if scenario != 'default': assert not default.exists(), 'Existing custom installation was relocated'
            run(app,'--smoke-test')
            cli('rollback')
            assert json.loads((installed/'_cyinstall/app-install.json').read_text())['version'] == args.version
            assert sentinel.read_text() == 'Preserve settings and evidence'
            print('PASS',scenario,'location, shortcut/name, startup, test-feed update, rollback and unchanged destination',flush=True)
        finally:
            cli('--yes','uninstall')
        assert sentinel.read_text() == 'Preserve settings and evidence'
        deadline = time.monotonic()+10
        while installed.exists() and time.monotonic()<deadline: time.sleep(.1)
        assert not installed.exists()
        print('PASS',scenario,'uninstall retains user data',flush=True)
