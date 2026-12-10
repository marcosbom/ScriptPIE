"""Build all GitHub Release distribution packages and SHA-256 checksums for ScriptPIE."""
from pathlib import Path
from datetime import datetime
import hashlib
import json
import shutil
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))
from version import read_version

VERSION = read_version(ROOT)
STAMP = datetime.now().strftime('%Y%m%d')
DIST = ROOT / 'dist'
DIST.mkdir(parents=True, exist_ok=True)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open('rb') as f:
        while True:
            chunk = f.read(1024 * 1024)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def write_sha256(zip_path: Path) -> str:
    digest = sha256_file(zip_path)
    (zip_path.with_suffix(zip_path.suffix + '.sha256')).write_text(
        f'{digest}  {zip_path.name}\n', encoding='utf-8'
    )
    return digest


def run_package(args: list[str]) -> None:
    cmd = [sys.executable, str(SCRIPT_DIR / 'package.py')] + args
    subprocess.run(cmd, cwd=ROOT, check=True)


def build_source_zip(dest_zip: Path) -> int:
    exclude_dirs = {'build', '.deps', 'dist', '.git', 'data', '__pycache__', '.vs', '.vscode', 'licenses'}
    exclude_exts = {'.pyc', '.pyo', '.obj', '.o', '.dmp'}
    top = dest_zip.stem
    count = 0
    with zipfile.ZipFile(dest_zip, 'w', zipfile.ZIP_DEFLATED) as zf:
        for path in sorted(ROOT.rglob('*')):
            if not path.is_file():
                continue
            rel = path.relative_to(ROOT)
            if any(part in exclude_dirs for part in rel.parts):
                continue
            if path.suffix.lower() in exclude_exts:
                continue
            zf.write(path, f'{top}/{rel.as_posix()}')
            count += 1
    return count


def main() -> int:
    verify_only = '--verify-only' in sys.argv[1:]
    base_dir = DIST / f'ScriptPIE-{VERSION}-win-x64-{STAMP}'
    speech_dir = DIST / f'ScriptPIE-{VERSION}-speech-pack-win-x64-{STAMP}'
    full_dir = DIST / f'ScriptPIE-{VERSION}-full-win-x64-{STAMP}'
    src_zip = DIST / f'ScriptPIE-{VERSION}-src-{STAMP}.zip'

    if not verify_only:
        for d in (base_dir, speech_dir, full_dir):
            if d.exists():
                shutil.rmtree(d)

        print('1/4 Packaging Portable Base...', flush=True)
        run_package(['--output', str(base_dir)])

        print('2/4 Packaging Speech Pack add-on...', flush=True)
        run_package(['--speech-pack', str(speech_dir)])

        print('3/4 Packaging Portable Full (Base + Speech)...', flush=True)
        run_package(['--with-speech', '--output', str(full_dir)])

    print('4/4 Packaging Source + Tests + Docs...', flush=True)
    src_files = build_source_zip(src_zip)

    # Verify extracted Base and Full in a path containing spaces & accents
    verify_root = ROOT / 'build' / 'Verificação portátil'
    if verify_root.exists():
        shutil.rmtree(verify_root)
    verify_root.mkdir(parents=True, exist_ok=True)

    print('Verifying Portable Base from extracted ZIP...', flush=True)
    base_zip = Path(str(base_dir) + '.zip')
    with zipfile.ZipFile(base_zip, 'r') as zf:
        zf.extractall(verify_root)
    base_check = subprocess.run(
        [sys.executable, str(SCRIPT_DIR / 'check_portable.py'), str(verify_root / base_dir.name)],
        cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, encoding='utf-8', errors='replace'
    )
    if base_check.returncode != 0:
        print('Portable Base verification FAILED:', base_check.stdout, base_check.stderr, file=sys.stderr)
        return 1
    base_verify_json = json.loads((ROOT / 'build' / 'portable-verification.json').read_text(encoding='utf-8'))

    print('Verifying Portable Full from extracted ZIP...', flush=True)
    full_zip = Path(str(full_dir) + '.zip')
    with zipfile.ZipFile(full_zip, 'r') as zf:
        zf.extractall(verify_root)
    full_check = subprocess.run(
        [sys.executable, str(SCRIPT_DIR / 'check_portable.py'), str(verify_root / full_dir.name)],
        cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, encoding='utf-8', errors='replace'
    )
    if full_check.returncode != 0:
        print('Portable Full verification FAILED:', full_check.stdout, full_check.stderr, file=sys.stderr)
        return 1
    full_verify_json = json.loads((ROOT / 'build' / 'portable-verification.json').read_text(encoding='utf-8'))

    # Clean temporary staging directories (keep ZIPs + .sha256)
    for d in (base_dir, speech_dir, full_dir, verify_root):
        if d.exists():
            shutil.rmtree(d)

    speech_zip = Path(str(speech_dir) + '.zip')
    artifacts = [base_zip, speech_zip, full_zip, src_zip]
    sums_lines = []
    summary = []
    for z in artifacts:
        digest = write_sha256(z)
        sums_lines.append(f'{digest}  {z.name}')
        with zipfile.ZipFile(z, 'r') as zf:
            file_count = sum(1 for info in zf.infolist() if not info.is_dir())
        summary.append({
            'file': z.name,
            'path': str(z),
            'bytes': z.stat().st_size,
            'mb': round(z.stat().st_size / (1024 * 1024), 2),
            'files': file_count,
            'sha256': digest,
        })

    sums_path = DIST / f'SHA256SUMS-{VERSION}-{STAMP}.txt'
    sums_path.write_text('\n'.join(sums_lines) + '\n', encoding='utf-8')

    report = {
        'version': VERSION,
        'date': STAMP,
        'artifacts': summary,
        'base_portable_check': {
            'exit_code': base_verify_json['exit_code'],
            'files_verified': base_verify_json['files_verified'],
        },
        'full_portable_check': {
            'exit_code': full_verify_json['exit_code'],
            'files_verified': full_verify_json['files_verified'],
        },
        'source_files': src_files,
        'checksums_file': str(sums_path),
    }
    print(json.dumps(report, indent=2, ensure_ascii=False))
    return 0


if __name__ == '__main__':
    sys.exit(main())
