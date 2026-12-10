"""Build and run the three-path HeapSort benchmark with the ScriptPIE Release build."""
from pathlib import Path
import os
import shutil
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BUILD = ROOT / 'build'
OUTPUT = BUILD / 'bench-spx-sort'
MINGW = ROOT / '.deps/Qt/Tools/mingw1310_64/bin'
GXX = MINGW / 'g++.exe'
LIBRARIES = [BUILD / f'libpie_{name}.a' for name in ('native', 'core', 'dyncall', 'dsp_loader')]
ENV = dict(os.environ, PATH=str(MINGW) + os.pathsep + os.environ.get('PATH', ''))
FLAGS = ['-std=c++17', '-O3', '-DNDEBUG', '-Wall', '-Wextra']


def run(*args, **options):
    return subprocess.run(list(map(str, args)), cwd=ROOT, env=ENV, check=True, **options)


def main():
    if not GXX.is_file() or any(not lib.is_file() for lib in LIBRARIES):
        raise SystemExit('Bootstrap and build ScriptPIE in Release before running the benchmark.')
    library = OUTPUT / 'Library'
    include = OUTPUT / 'Include'
    library.mkdir(parents=True, exist_ok=True)
    include.mkdir(parents=True, exist_ok=True)
    shutil.copy2(BUILD / 'bin/Library/dsp.dll', library / 'dsp.dll')
    for directory, name in [(library, 'OrdenacaoBench.spx'), (include, 'OrdenacaoBench.spi')]:
        shutil.copy2(HERE / name, directory / name)
    run(GXX, *FLAGS, '-shared', HERE / 'ordenacao_dll.cpp', '-o', library / 'OrdenacaoBench.dll')
    runner = OUTPUT / 'spx_sort_bench.exe'
    run(GXX, *FLAGS, '-DNOMINMAX', '-DWIN32_LEAN_AND_MEAN', '-I' + str(ROOT / 'src'), HERE / 'bench.cpp',
        '-Wl,--start-group', *LIBRARIES, '-Wl,--end-group', '-ladvapi32', '-lsetupapi', '-lhid', '-o', runner)
    result = run(runner, OUTPUT, stdout=subprocess.PIPE, text=True, encoding='ascii', timeout=120)
    (OUTPUT / 'results-dsp-pilot.csv').write_bytes(result.stdout.encode('ascii'))
    print(result.stdout, end='', flush=True)


if __name__ == '__main__':
    main()
