"""Build with the exact portable Qt/MinGW kit downloaded by bootstrap.py.

Automatically increments PATCH in VERSION on every compilation that produces new build output
(rolling back generated version headers if compilation fails, and skipping bump if no work is needed).
Pass --no-bump to build without incrementing PATCH, or --force-bump to always increment PATCH.
"""
from pathlib import Path
import argparse
import os
import subprocess
import sys

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))
import version as version_mod

ROOT = SCRIPT_DIR.parent
QT = ROOT / '.deps/Qt'
MINGW = QT / 'Tools/mingw1310_64/bin'
TOOLS = Path(r'C:\MinGW_64\bin')


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--no-bump', action='store_true', help='Do not increment PATCH version on this build.')
    group.add_argument('--force-bump', action='store_true', help='Increment PATCH even if ninja reports no work to do.')
    args = parser.parse_args()

    env = dict(os.environ)
    env['PATH'] = str(MINGW) + os.pathsep + str(QT / 'bin') + os.pathsep + str(TOOLS) + os.pathsep + env.get('PATH', '')
    cmake = str(TOOLS / 'cmake.exe')
    ninja = str(TOOLS / 'ninja.exe')

    original = version_mod.read_version_tuple(ROOT)
    version_mod.sync_generated(original, ROOT)

    subprocess.run([sys.executable, str(ROOT / 'scripts/bootstrap_dyncall.py')], env=env, check=True)
    subprocess.run([
        cmake,
        '-S', str(ROOT),
        '-B', str(ROOT / 'build'),
        '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Release',
        '-DCMAKE_CXX_COMPILER=' + str(MINGW / 'g++.exe'),
        '-DCMAKE_C_COMPILER=' + str(MINGW / 'gcc.exe'),
        '-DCMAKE_ASM_COMPILER=' + str(MINGW / 'gcc.exe'),
        '-DCMAKE_RC_COMPILER=' + str(MINGW / 'windres.exe'),
        '-DCMAKE_MAKE_PROGRAM=' + ninja,
        '-DCMAKE_PREFIX_PATH=' + str(QT) + ';' + str(ROOT / '.deps/SDL3-3.4.20/x86_64-w64-mingw32'),
    ], env=env, check=True)

    dry = subprocess.run([ninja, '-C', str(ROOT / 'build'), '-n'], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    has_work = (dry.returncode != 0) or ('no work to do.' not in dry.stdout.lower())

    if not has_work and not args.force_bump:
        print(f'Sem alteracoes para compilar: ScriptPIE {version_mod.format_version(original)}', flush=True)
        return 0

    target = original if args.no_bump else version_mod.bump_tuple(original, 'patch')
    if target != original:
        version_mod.sync_generated(target, ROOT)

    try:
        subprocess.run([cmake, '--build', str(ROOT / 'build'), '--parallel', '2'], env=env, check=True)
    except Exception:
        if target != original:
            version_mod.sync_generated(original, ROOT)
        raise

    if target != original:
        version_mod.write_version_tuple(target, ROOT)
    print(f'Build concluido: ScriptPIE {version_mod.format_version(target)}', flush=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
