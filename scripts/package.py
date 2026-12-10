"""Stage the portable runtime and optionally produce the distribution ZIP."""
from pathlib import Path
import argparse
import shutil, sys, json, hashlib, urllib.request, zipfile
ROOT=Path(__file__).resolve().parents[1]
SCRIPT_DIR=Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0,str(SCRIPT_DIR))
from version import read_version
QT=ROOT/'.deps/Qt'
SDL=ROOT/'.deps/SDL3-3.4.20/x86_64-w64-mingw32'
MINGW=QT/'Tools/mingw1310_64/bin'
BUILD=ROOT/'build/bin'
parser=argparse.ArgumentParser(description=__doc__)
mode=parser.add_mutually_exclusive_group()
mode.add_argument('--dev',action='store_true')
mode.add_argument('--output',type=Path,help='Portable directory; the ZIP is written alongside it.')
mode.add_argument('--speech-pack',type=Path,help='Standalone Speech add-on directory/ZIP (Library/Speech.spx + speech.dll + PT-BR/EN-US models).')
parser.add_argument('--with-speech',action='store_true',help='Include Speech.spx, speech.dll, and PT-BR/EN-US models in the portable build.')
parser.add_argument('--verification',type=Path,default=ROOT/'build/verification.json',help='Verification report to include in the distribution.')
options=parser.parse_args()
VERSION=read_version(ROOT)
TARGET=BUILD if options.dev else (options.speech_pack or options.output or ROOT/f'dist/ScriptPIE-{VERSION}-win-x64')
TARGET.mkdir(parents=True,exist_ok=True)
for name in ('Library', 'Include'):
    (TARGET / name).mkdir(exist_ok=True)

def copy(source,relative):
    dest=TARGET/relative
    if source.resolve()==dest.resolve(): return
    dest.parent.mkdir(parents=True,exist_ok=True)
    shutil.copy2(source,dest)

def stage_speech_assets(dest_root: Path):
    speech_deps = ROOT / '.deps/speech'
    if not (speech_deps / 'bin').is_dir():
        raise RuntimeError('Speech dependencies not found in .deps/speech. Run scripts/bootstrap_speech.py first.')
    for name in ('speech.dll', 'Speech.spx'):
        src = BUILD / 'Library' / name
        dst = dest_root / 'Library' / name
        if src.resolve() != dst.resolve():
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, dst)
    speech_dst = dest_root / 'Library' / 'speech'
    for sub in ('bin', 'stt', 'tts'):
        shutil.copytree(speech_deps / sub, speech_dst / sub, dirs_exist_ok=True)

if options.speech_pack:
    stage_speech_assets(TARGET)
    for sp in (ROOT/'examples').rglob('Speech_Voz.spie'):
        copy(sp, Path('examples') / sp.relative_to(ROOT/'examples'))
    if (ROOT/'docs/SPEECH_API.md').exists():
        copy(ROOT/'docs/SPEECH_API.md', 'docs/SPEECH_API.md')
    manifest={str(p.relative_to(TARGET)):hashlib.sha256(p.read_bytes()).hexdigest() for p in TARGET.rglob('*') if p.is_file() and p.name!='SHA256.json'}
    (TARGET/'SHA256.json').write_text(json.dumps(manifest,indent=2),encoding='utf-8')
    archive=str(TARGET)+'.zip'
    with zipfile.ZipFile(archive,'w',zipfile.ZIP_DEFLATED) as output:
        for path in sorted(TARGET.rglob('*')):
            if path.is_file():
                output.write(path, path.relative_to(TARGET).as_posix())
    print('Speech pack:', TARGET, flush=True)
    print('ZIP:', archive, flush=True)
    sys.exit(0)

copy(BUILD/'ScriptPIE.exe','ScriptPIE.exe')
if (BUILD/'ScriptPIERuntime.exe').exists():
    copy(BUILD/'ScriptPIERuntime.exe','ScriptPIERuntime.exe')
libs=['pie_runtime.dll','dsp.dll','Filter.spx','Mahony.spx','Madgwick.spx','regex.dll','Regex.spx','http.dll','Http.spx','profile.dll','Profile.spx']
libs+=['controllers.dll','XInput.spx','DualShock.spx','registry.dll','Registry.spx']
if options.dev:
    libs+=['speech.dll','Speech.spx']
for name in libs:
    copy(BUILD/'Library'/name,Path('Library')/name)
if not options.dev and options.with_speech:
    stage_speech_assets(TARGET)
for name in ['Qt6Core.dll','Qt6Gui.dll','Qt6Widgets.dll','Qt6Svg.dll']:copy(QT/'bin'/name,name)
for name in ['libgcc_s_seh-1.dll','libstdc++-6.dll','libwinpthread-1.dll']:copy(MINGW/name,name)
copy(SDL/'bin/SDL3.dll','SDL3.dll')
copy(QT/'plugins/platforms/qwindows.dll','plugins/platforms/qwindows.dll')
copy(QT/'plugins/imageformats/qsvg.dll','plugins/imageformats/qsvg.dll')
(TARGET/'qt.conf').write_text('[Paths]\nPrefix=.\nPlugins=plugins\n',encoding='utf-8')
if not options.dev:
    licenses=ROOT/'licenses';licenses.mkdir(exist_ok=True)
    for name,url in {
        'LGPL-3.0.txt':'https://raw.githubusercontent.com/qt/qtbase/v6.8.3/LICENSES/LGPL-3.0-only.txt',
        'GPL-3.0.txt':'https://raw.githubusercontent.com/qt/qtbase/v6.8.3/LICENSES/GPL-3.0-only.txt',
        'GCC-Runtime-Library-Exception.txt':'https://raw.githubusercontent.com/gcc-mirror/gcc/releases/gcc-13.1.0/COPYING.RUNTIME',
    }.items():
        if not (licenses/name).exists():
            with urllib.request.urlopen(url,timeout=60) as source:(licenses/name).write_bytes(source.read())
    shutil.copytree(licenses,TARGET/'licenses',dirs_exist_ok=True)
    copy(ROOT/'.deps/SDL3-3.4.20/LICENSE.txt','licenses/SDL3.txt')
    copy(ROOT/'.deps/dyncall-1.4/LICENSE','licenses/dyncall.txt')
    shutil.copytree(MINGW.parent/'licenses',TARGET/'licenses/mingw',dirs_exist_ok=True)
    shutil.copytree(QT/'sbom',TARGET/'licenses/qt-sbom',dirs_exist_ok=True)
    for name in ['VERSION','LICENSE','README.md','THIRD_PARTY.md']:
        if (ROOT/name).exists():copy(ROOT/name,name)
    if (ROOT/'examples').exists():shutil.copytree(ROOT/'examples',TARGET/'examples',dirs_exist_ok=True)
    for path in (ROOT/'examples').rglob('*.spi'):
        if not (TARGET/'Include'/path.name).exists():copy(path,Path('Include')/path.name)
    if (ROOT/'docs').exists():shutil.copytree(ROOT/'docs',TARGET/'docs',dirs_exist_ok=True)
    copy(ROOT/'IDE ScriptPIE em execução.png','docs/layout-reference.png')
    copy(options.verification,'docs/verification.json')
    (TARGET/'data').mkdir(exist_ok=True)
    manifest={str(p.relative_to(TARGET)):hashlib.sha256(p.read_bytes()).hexdigest() for p in TARGET.rglob('*') if p.is_file() and 'data' not in p.relative_to(TARGET).parts and p.name!='SHA256.json'}
    (TARGET/'SHA256.json').write_text(json.dumps(manifest,indent=2),encoding='utf-8')
    archive=str(TARGET)+'.zip'
    with zipfile.ZipFile(archive,'w',zipfile.ZIP_DEFLATED) as output:
        for name in ('data', 'Library', 'Include'):
            output.writestr(TARGET.name+'/'+name+'/',b'')
        for path in sorted(TARGET.rglob('*')):
            if path.is_file() and path.relative_to(TARGET).parts[0]!='data':
                output.write(path,TARGET.name+'/'+path.relative_to(TARGET).as_posix())
    print('Portable:',TARGET,flush=True)
    print('ZIP:',archive,flush=True)
print('Runtime staged:',TARGET,flush=True)
