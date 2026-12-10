"""Download and stage offline Speech runtimes (Vosk + sherpa-onnx) and PT-BR/EN-US models."""
from pathlib import Path
import concurrent.futures
import hashlib
import shutil
import tarfile
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
DEPS = ROOT / ".deps"
CACHE = DEPS / "downloads"
SPEECH = DEPS / "speech"
CACHE.mkdir(parents=True, exist_ok=True)

SHERPA_TAG = "v1.13.8"
SHERPA_ARCHIVE = f"sherpa-onnx-{SHERPA_TAG}-win-x64-shared-MT-Release-lib.tar.bz2"
SHERPA_HEADER_URL = f"https://raw.githubusercontent.com/k2-fsa/sherpa-onnx/{SHERPA_TAG}/sherpa-onnx/c-api/c-api.h"

ASSETS = [
    (
        SHERPA_ARCHIVE,
        f"https://github.com/k2-fsa/sherpa-onnx/releases/download/{SHERPA_TAG}/{SHERPA_ARCHIVE}",
        "b8eedf41bd6d3779218887b48367bb7a3ece5aaa7667f01f69ee823a12b0a9e7",
    ),
    (
        f"sherpa-onnx-{SHERPA_TAG}-c-api.h",
        SHERPA_HEADER_URL,
        "2a1b95084be8fd1deb3228fcad2fd3f7f0258b64582f7402281ec174c7b7f4ce",
    ),
    (
        "vosk-win64-0.3.45.zip",
        "https://github.com/alphacep/vosk-api/releases/download/v0.3.45/vosk-win64-0.3.45.zip",
        "f1dcc9cca460630f81ea8f71794f69c80bed6556d2a4e6237b5785e1d2dff34b",
    ),
    (
        "vosk-model-small-pt-0.3.zip",
        "https://alphacephei.com/vosk/models/vosk-model-small-pt-0.3.zip",
        "6e1ce909032e1afa7a88e68a3d628ecafff302bdf195befab308826c395e93b7",
    ),
    (
        "vosk-model-small-en-us-0.15.zip",
        "https://alphacephei.com/vosk/models/vosk-model-small-en-us-0.15.zip",
        "30f26242c4eb449f948e42cb302dd7a686cb29a3423a8367f99ff41780942498",
    ),
    (
        "vits-piper-pt_BR-faber-medium.tar.bz2",
        "https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/vits-piper-pt_BR-faber-medium.tar.bz2",
        "7add3f923ad6bc25ca8a192805fd1a64d1b3893e4611c4a9719545a825039a83",
    ),
    (
        "vits-piper-en_US-lessac-medium.tar.bz2",
        "https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/vits-piper-en_US-lessac-medium.tar.bz2",
        "9e3febfacf0abf4270172d2958bcec246032b7e88efc2720840cc80c93de334e",
    ),
]


def download(name: str, url: str, expected_sha: str) -> Path:
    path = CACHE / name
    if not path.exists():
        print("Download:", name, flush=True)
        req = urllib.request.Request(url, headers={"User-Agent": "ScriptPIE"})
        part = path.with_suffix(path.suffix + ".part")
        with urllib.request.urlopen(req, timeout=300) as src, part.open("wb") as dst:
            while chunk := src.read(1024 * 1024):
                dst.write(chunk)
        part.replace(path)
    digest = hashlib.file_digest(path.open("rb"), "sha256").hexdigest()
    if expected_sha and digest != expected_sha:
        raise RuntimeError(f"Checksum mismatch for {name}: got {digest}, expected {expected_sha}")
    print(f"Cached: {name} ({path.stat().st_size} bytes) sha256={digest}", flush=True)
    return path


def extract_archive(archive: Path, dest: Path) -> None:
    if dest.exists():
        shutil.rmtree(dest)
    dest.mkdir(parents=True, exist_ok=True)
    if archive.suffix == ".zip":
        with zipfile.ZipFile(archive) as z:
            z.extractall(dest)
    else:
        with tarfile.open(archive, "r:bz2") as t:
            t.extractall(dest)


def single_subdir(path: Path) -> Path:
    children = [p for p in path.iterdir() if p.is_dir()]
    return children[0] if len(children) == 1 else path


def main() -> None:
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        downloaded = dict(
            zip(
                [name for name, _, _ in ASSETS],
                pool.map(lambda item: download(*item), ASSETS),
            )
        )

    raw = DEPS / "speech_raw"
    bin_dir = SPEECH / "bin"
    inc_dir = SPEECH / "include"
    stt_dir = SPEECH / "stt"
    tts_dir = SPEECH / "tts"

    for d in (bin_dir, inc_dir, stt_dir, tts_dir):
        if d.exists():
            shutil.rmtree(d)
        d.mkdir(parents=True, exist_ok=True)

    # 1. sherpa-onnx C API DLLs + headers
    sherpa_raw = raw / "sherpa"
    extract_archive(downloaded[SHERPA_ARCHIVE], sherpa_raw)
    sherpa_root = single_subdir(sherpa_raw)
    for dll in sherpa_root.rglob("*.dll"):
        if dll.name == "sherpa-onnx-cxx-api.dll":
            continue
        shutil.copy2(dll, bin_dir / dll.name)
    shutil.copy2(downloaded[f"sherpa-onnx-{SHERPA_TAG}-c-api.h"], inc_dir / "sherpa-onnx-c-api.h")

    # 2. Vosk DLLs + header
    vosk_raw = raw / "vosk"
    extract_archive(downloaded["vosk-win64-0.3.45.zip"], vosk_raw)
    vosk_root = single_subdir(vosk_raw)
    for dll in vosk_root.rglob("*.dll"):
        shutil.copy2(dll, bin_dir / dll.name)
    for hdr in vosk_root.rglob("*.h"):
        shutil.copy2(hdr, inc_dir / hdr.name)

    # 3. STT models (PT-BR, EN-US)
    for lang, archive_name in (
        ("pt-BR", "vosk-model-small-pt-0.3.zip"),
        ("en-US", "vosk-model-small-en-us-0.15.zip"),
    ):
        tmp = raw / f"stt_{lang}"
        extract_archive(downloaded[archive_name], tmp)
        shutil.copytree(single_subdir(tmp), stt_dir / lang)

    # 4. TTS Piper models (PT-BR, EN-US) + shared espeak-ng-data
    espeak_copied = False
    for lang, archive_name in (
        ("pt-BR", "vits-piper-pt_BR-faber-medium.tar.bz2"),
        ("en-US", "vits-piper-en_US-lessac-medium.tar.bz2"),
    ):
        tmp = raw / f"tts_{lang}"
        extract_archive(downloaded[archive_name], tmp)
        src = single_subdir(tmp)
        dst = tts_dir / lang
        dst.mkdir(parents=True, exist_ok=True)
        for item in src.iterdir():
            if item.name == "espeak-ng-data":
                if not espeak_copied:
                    shutil.copytree(item, bin_dir / "espeak-ng-data")
                    espeak_copied = True
                continue
            if item.is_file():
                shutil.copy2(item, dst / item.name)
            elif item.is_dir():
                shutil.copytree(item, dst / item.name)

    shutil.rmtree(raw, ignore_errors=True)

    print("BIN:", sorted(p.name for p in bin_dir.iterdir()), flush=True)
    print("INC:", sorted(str(p.relative_to(inc_dir)) for p in inc_dir.rglob("*.h")), flush=True)
    print("STT pt-BR:", sorted(p.name for p in (stt_dir / "pt-BR").iterdir()), flush=True)
    print("STT en-US:", sorted(p.name for p in (stt_dir / "en-US").iterdir()), flush=True)
    print("TTS pt-BR:", sorted(p.name for p in (tts_dir / "pt-BR").iterdir()), flush=True)
    print("TTS en-US:", sorted(p.name for p in (tts_dir / "en-US").iterdir()), flush=True)


if __name__ == "__main__":
    main()
