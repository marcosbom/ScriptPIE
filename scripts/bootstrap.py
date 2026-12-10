"""Download pinned portable development dependencies; no system installation."""
from pathlib import Path
import concurrent.futures, hashlib, subprocess, urllib.request, xml.etree.ElementTree as ET, zipfile
ROOT = Path(__file__).resolve().parents[1]
DEPS = ROOT / '.deps'
CACHE = DEPS / 'downloads'
SEVEN = r'C:\LegacyBridge\tools\7za2605\7za.exe'
CACHE.mkdir(parents=True, exist_ok=True)

def download(url, name, sha=None):
    path = CACHE / name
    if not path.exists():
        print('Download:', name, flush=True)
        with urllib.request.urlopen(url, timeout=120) as src, path.with_suffix('.part').open('wb') as dst:
            while chunk := src.read(1024 * 1024): dst.write(chunk)
        path.with_suffix('.part').replace(path)
    if sha:
        algorithm = 'sha256' if len(sha) == 64 else 'sha1'
        actual = hashlib.file_digest(path.open('rb'), algorithm).hexdigest()
        if actual != sha: raise RuntimeError('Checksum mismatch: ' + name)
    return path

def qt_package(repo, package, prefixes, destination):
    xml = ET.fromstring(urllib.request.urlopen(repo + '/Updates.xml', timeout=120).read())
    entry = next(p for p in xml.findall('PackageUpdate') if p.findtext('Name') == package)
    version = entry.findtext('Version')
    for archive in entry.findtext('DownloadableArchives').split(','):
        archive = archive.strip()
        if not any(archive.startswith(p) for p in prefixes): continue
        url = f'{repo}/{package}/{version}{archive}'
        checksum = urllib.request.urlopen(url + '.sha1', timeout=120).read().decode().split()[0]
        file = download(url, archive, checksum)
        marker = DEPS / (archive + '.extracted')
        if not marker.exists():
            destination.mkdir(parents=True, exist_ok=True)
            subprocess.run([SEVEN, 'x', '-y', '-bso0', str(file), '-o' + str(destination)], check=True)
            marker.touch()
        print('Ready:', archive, flush=True)

jobs = [
    ('https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_683/qt6_683', 'qt.qt6.683.win64_mingw', ['qtbase-', 'qtsvg-', 'MinGW-w64-'], DEPS / 'Qt'),
    ('https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/tools_mingw1310', 'qt.tools.win64_mingw1310', ['mingw1310'], DEPS / 'Qt'),
]
with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
    list(pool.map(lambda args: qt_package(*args), jobs))
sdl = download('https://github.com/libsdl-org/SDL/releases/download/release-3.4.20/SDL3-devel-3.4.20-mingw.zip', 'SDL3-devel-3.4.20-mingw.zip', '5d321d3d2d499cfabad3023921e4b56bbec03558060f4e195ce626d200126442')
with zipfile.ZipFile(sdl) as z: z.extractall(DEPS)
print('Qt:', list((DEPS / 'Qt').glob('**/Qt6Config.cmake')), flush=True)
print('Compiler:', list((DEPS / 'Qt').glob('**/g++.exe')), flush=True)
print('SDL:', list(DEPS.glob('**/SDL3Config.cmake')), flush=True)
