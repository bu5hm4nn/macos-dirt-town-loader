from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

base = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='DTM test ') as folder:
    root = Path(folder)
    shutil.copytree(base / 'build/mods/hello', root / 'mods/hello')
    log = root / 'mods/modloader.log'
    manifest = root / 'mods/hello/mod.toml'
    ini = root / 'mod_configs/hello.ini'

    def run(host='host', mod='hello', expected=0):
        start = len(log.read_text()) if log.exists() else 0
        result = subprocess.run([sys.executable, base / 'launch.py', '--game', base / 'build' / host,
                                 '--root', root, mod, mod])
        assert result.returncode == expected, result
        return log.read_text()[start:] if log.exists() else ''

    plain = run('plain')
    assert 'hello; tick=0 frame=0' in plain and 'tick 42' not in plain, plain
    assert ini.read_text() == 'greeting = welcome\n'
    ini.write_text('# keep\nother = 3\ngreeting = hi\n')
    events = run()
    assert 'hi; tick=1 frame=1' in events and events.count('tick 42') == 1, events
    assert 'frame 43 gui=1' in events and ini.read_text().startswith('# keep\nother = 3\n')
    text = manifest.read_text()
    manifest.write_text(text.replace('"tick", ', ''))
    assert 'welcome; tick=0 frame=1' in run()
    for old, new in [('true', 'false'), ('hello.dylib', 'hello.dll'), ('any', 'windows-build')]:
        manifest.write_text(text.replace(old, new))
        assert not run(expected=2)
    assert not run(mod='../hello', expected=2)
    print('PASS: native binding, settings, event gating, dispatch, launcher rejection cases')
