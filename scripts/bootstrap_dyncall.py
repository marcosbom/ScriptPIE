"""Fetch the pinned dyncall source used by the Windows x64 Declare backend."""
from pathlib import Path
import hashlib, urllib.request, zipfile, io
ROOT=Path(__file__).resolve().parents[1]
TARGET=ROOT/'.deps/dyncall-1.4'
if (TARGET/'dyncall/dyncall.h').exists():
    print('dyncall 1.4 already present')
else:
    data=urllib.request.urlopen('https://dyncall.org/r1.4/dyncall-1.4.zip',timeout=60).read()
    digest=hashlib.sha256(data).hexdigest()
    if digest!='877d62fe1beb41e21c9518144065074b35331aeeee303d6452e2482a5cb6500e':raise RuntimeError('dyncall SHA256 mismatch: '+digest)
    with zipfile.ZipFile(io.BytesIO(data)) as archive:archive.extractall(ROOT/'.deps')
    print('dyncall 1.4 fetched and SHA256 verified:',TARGET)
