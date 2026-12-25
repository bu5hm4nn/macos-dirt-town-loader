"""Opt-in launch for local, trusted arm64 plugins. Python 3.11+."""
import argparse
import json
import os
from pathlib import Path
import re
import tomllib

ROOT = Path(__file__).resolve().parent
GAME = Path.home() / 'Library/Application Support/Steam/steamapps/common/Dirt Town/Dirt Town'


def plugin(root, name):
    if not re.fullmatch(r'[A-Za-z0-9_-]+', name):
        raise ValueError(f'Invalid plugin id: {name}')
    folder = root / 'mods' / name
    manifest = folder / 'mod.toml'
    if folder.resolve() != folder or manifest.is_symlink():
        raise ValueError(f'Unexpected symlink: {folder}')
    with manifest.open('rb') as f:
        m = tomllib.load(f)
    if m.get('enabled', True) is False:
        return None
    if m.get('enabled', True) is not True or m.get('game') != ['any']:
        raise ValueError(f'{name}: only explicitly build-independent plugins supported')
    binary = folder / (name + '.dylib')
    if m.get('needs') != [binary.name] or not binary.is_file() or binary.is_symlink():
        raise ValueError(f'{name}: expected one native plugin: {binary}')
    events = m.get('events', [])
    if not isinstance(events, list) or not all(isinstance(e, str) for e in events):
        raise ValueError(f'{name}: invalid events')
    defaults = {}
    for setting in m.get('setting', []):
        key, value = setting['name'], setting['default']
        if not isinstance(key, str) or not isinstance(value, str) or not key or key in defaults or key.strip() != key or key.startswith(('#', ';')) or '=' in key or any(c in key + value for c in '\r\n\0'):
            raise ValueError(f'{name}: malformed or duplicate setting')
        defaults[key] = value
    return dict(id=name, path=str(binary), defaults=defaults, events=events)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--game', type=Path, default=GAME)
    p.add_argument('--root', type=Path, help='parent of mods/ and mod_configs/ (default: game directory)')
    p.add_argument('mods', nargs='+', help='trusted mod folder names, in load order')
    a = p.parse_args()
    try:
        game = a.game.resolve(strict=True)
        loader = (ROOT / 'build/libdtm.dylib').resolve(strict=True)
        root = (a.root or game.parent).resolve(strict=True)
        mods = [m for name in dict.fromkeys(a.mods) if (m := plugin(root, name))]
        if not mods:
            p.error('No enabled plugins')
        if ':' in str(loader) or os.getenv('DYLD_INSERT_LIBRARIES'):
            p.error('Cannot safely compose DYLD_INSERT_LIBRARIES')
        env = dict(os.environ, DYLD_INSERT_LIBRARIES=str(loader),
                   DTM_PLAN=json.dumps(dict(game=str(game), root=str(root), mods=mods)))
        os.chdir(game.parent)
        os.execve(game, [str(game)], env)
    except (OSError, ValueError, KeyError, TypeError) as exc:
        p.error(str(exc))


if __name__ == '__main__':
    main()
