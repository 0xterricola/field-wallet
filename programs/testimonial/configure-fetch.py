#!/usr/bin/env python3
"""Apply resource-only Cargo configuration in a disposable upstream checkout."""
import pathlib
import re
import sys
import tomllib

root = pathlib.Path(sys.argv[1])
config = root / '.cargo' / 'config.toml'
if (config.parent / 'config').exists():
    raise SystemExit('Legacy Cargo config exists; refusing ambiguous configuration')
original = config.read_text() if config.exists() else ''
settings = {
    'net': {'git-fetch-with-cli': True},
    'build': {'jobs': 2},
    'env': {
        'GIT_CONFIG_COUNT': '3',
        'GIT_CONFIG_KEY_0': 'pack.threads',
        'GIT_CONFIG_VALUE_0': '1',
        'GIT_CONFIG_KEY_1': 'core.deltaBaseCacheLimit',
        'GIT_CONFIG_VALUE_1': '64m',
        'GIT_CONFIG_KEY_2': 'gc.auto',
        'GIT_CONFIG_VALUE_2': '0',
    },
}
text = original
for section, entries in settings.items():
    old = tomllib.loads(text).get(section, {})
    lines = []
    for key, value in entries.items():
        if key in old:
            if old[key] != value:
                raise SystemExit(f'Conflicting upstream Cargo setting: {section}.{key}')
            continue
        literal = 'true' if value is True else str(value) if isinstance(value, int) else f'"{value}"'
        lines.append(f'{key} = {literal}\n')
    if not lines:
        continue
    match = re.search(r'^\s*\[' + re.escape(section) + r'\][ \t]*(?:#.*)?$', text, re.M)
    if match:
        pos = match.end()
        text = text[:pos] + '\n' + ''.join(lines) + text[pos:]
    elif section not in tomllib.loads(text):
        text = text.rstrip() + f'\n\n[{section}]\n' + ''.join(lines)
    else:
        raise SystemExit(f'Cannot safely extend Cargo section {section}')
parsed = tomllib.loads(text)
for section, entries in settings.items():
    for key, value in entries.items():
        assert parsed[section][key] == value
config.parent.mkdir(exist_ok=True)
config.write_text(text)
print('PASS: Cargo Git CLI and bounded pack processing configured')
