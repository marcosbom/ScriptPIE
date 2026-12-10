"""Single source of truth for ScriptPIE versioning (MAJOR.MINOR.PATCH).

Rules:
- MAJOR: language change or change in how ScriptPIE works (resets MINOR and PATCH to 0).
- MINOR: each new first-class object added (resets PATCH to 0).
- PATCH: each successful compilation (incremented automatically by scripts/build.py).
"""
from pathlib import Path
import argparse
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
VERSION_FILE = ROOT / 'VERSION'
VERSION_RE = re.compile(r'^\s*(\d+)\.(\d+)\.(\d+)\s*$')


def parse_version(text: str) -> tuple[int, int, int]:
    match = VERSION_RE.match(text)
    if not match:
        raise ValueError(f'Invalid version format (expected MAJOR.MINOR.PATCH): {text!r}')
    return int(match.group(1)), int(match.group(2)), int(match.group(3))


def format_version(parts: tuple[int, int, int]) -> str:
    return f'{parts[0]}.{parts[1]}.{parts[2]}'


def read_version_tuple(root: Path = ROOT) -> tuple[int, int, int]:
    return parse_version((root / 'VERSION').read_text(encoding='utf-8'))


def read_version(root: Path = ROOT) -> str:
    return format_version(read_version_tuple(root))


def write_version_tuple(parts: tuple[int, int, int], root: Path = ROOT) -> str:
    text = format_version(parts)
    (root / 'VERSION').write_text(text + '\n', encoding='utf-8')
    return text


def bump_tuple(parts: tuple[int, int, int], level: str) -> tuple[int, int, int]:
    major, minor, patch = parts
    if level == 'major':
        return (major + 1, 0, 0)
    if level == 'minor':
        return (major, minor + 1, 0)
    if level == 'patch':
        return (major, minor, patch + 1)
    raise ValueError(f'Unknown bump level: {level}')


def _write_if_changed(path: Path, content: str) -> bool:
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists() and path.read_text(encoding='utf-8') == content:
        return False
    path.write_text(content, encoding='utf-8')
    return True


def sync_generated(parts: tuple[int, int, int] | None = None, root: Path = ROOT) -> tuple[int, int, int]:
    if parts is None:
        parts = read_version_tuple(root)
    major, minor, patch = parts
    text = format_version(parts)
    gen_dir = root / 'build' / 'generated'

    header = (
        '// Auto-generated from VERSION by scripts/version.py or CMake. Do not edit.\n'
        '#pragma once\n'
        f'#define SCRIPTPIE_VERSION_MAJOR {major}\n'
        f'#define SCRIPTPIE_VERSION_MINOR {minor}\n'
        f'#define SCRIPTPIE_VERSION_PATCH {patch}\n'
        f'#define SCRIPTPIE_VERSION_STRING "{text}"\n'
    )
    rc = (
        '// Auto-generated from VERSION by scripts/version.py or CMake. Do not edit.\n'
        '#include <winver.h>\n\n'
        'VS_VERSION_INFO VERSIONINFO\n'
        f' FILEVERSION {major},{minor},{patch},0\n'
        f' PRODUCTVERSION {major},{minor},{patch},0\n'
        ' FILEFLAGSMASK 0x3fL\n'
        ' FILEFLAGS 0x0L\n'
        ' FILEOS VOS_NT_WINDOWS32\n'
        ' FILETYPE VFT_APP\n'
        ' FILESUBTYPE 0x0L\n'
        'BEGIN\n'
        '    BLOCK "StringFileInfo"\n'
        '    BEGIN\n'
        '        BLOCK "041604b0"\n'
        '        BEGIN\n'
        '            VALUE "CompanyName", "ScriptPIE"\n'
        '            VALUE "FileDescription", "ScriptPIE - IDE portatil de automacao por scripts"\n'
        f'            VALUE "FileVersion", "{text}.0"\n'
        '            VALUE "InternalName", "ScriptPIE"\n'
        '            VALUE "OriginalFilename", "ScriptPIE.exe"\n'
        '            VALUE "ProductName", "ScriptPIE"\n'
        f'            VALUE "ProductVersion", "{text}"\n'
        '        END\n'
        '    END\n'
        '    BLOCK "VarFileInfo"\n'
        '    BEGIN\n'
        '        VALUE "Translation", 0x0416, 1200\n'
        '    END\n'
        'END\n'
    )
    _write_if_changed(gen_dir / 'VersionGenerated.h', header)
    _write_if_changed(gen_dir / 'ScriptPIE.rc', rc)
    return parts


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description='Manage ScriptPIE VERSION (MAJOR.MINOR.PATCH).')
    sub = parser.add_subparsers(dest='command')
    sub.add_parser('show', help='Print current version.')
    sub.add_parser('major', help='Increment MAJOR (language or workflow change) and reset MINOR/PATCH.')
    sub.add_parser('minor', help='Increment MINOR (new object added) and reset PATCH.')
    sub.add_parser('patch', help='Increment PATCH (compilation).')
    set_p = sub.add_parser('set', help='Set explicit MAJOR.MINOR.PATCH version.')
    set_p.add_argument('value')
    sub.add_parser('sync', help='Synchronize build/generated/VersionGenerated.h and ScriptPIE.rc from VERSION.')

    args = parser.parse_args(argv)
    cmd = args.command or 'show'

    if cmd == 'show':
        print(read_version())
        return 0
    if cmd == 'sync':
        parts = sync_generated()
        print(f'Synced {format_version(parts)}')
        return 0
    if cmd == 'set':
        parts = parse_version(args.value)
        text = write_version_tuple(parts)
        sync_generated(parts)
        print(text)
        return 0
    if cmd in ('major', 'minor', 'patch'):
        old = read_version_tuple()
        new = bump_tuple(old, cmd)
        text = write_version_tuple(new)
        sync_generated(new)
        print(f'{format_version(old)} -> {text}')
        return 0
    return 1


if __name__ == '__main__':
    sys.exit(main())
