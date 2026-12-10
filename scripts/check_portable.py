"""Verify the extracted distribution from a path containing spaces and accents."""
from pathlib import Path
import hashlib, json, os, subprocess, sys
ROOT=Path(__file__).resolve().parents[1]
SCRIPT_DIR=Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0,str(SCRIPT_DIR))
from version import read_version
APP=Path(sys.argv[1]) if len(sys.argv)>1 else ROOT/f'build/Verificação portátil/ScriptPIE-{read_version(ROOT)}-win-x64'
manifest=json.loads((APP/'SHA256.json').read_text(encoding='utf-8'))
for name,expected in manifest.items():
    actual=hashlib.sha256((APP/name).read_bytes()).hexdigest()
    if actual!=expected:raise RuntimeError('Checksum mismatch: '+name)
env=dict(os.environ)
env['PATH']=str(Path(env.get('SystemRoot',r'C:\Windows'))/'System32')+os.pathsep+env.get('SystemRoot',r'C:\Windows')
for name in ['QT_PLUGIN_PATH','QT_QPA_PLATFORM_PLUGIN_PATH','QT_QPA_PLATFORM']:env.pop(name,None)
report=ROOT/'build/portable-smoke.txt'
result=subprocess.run([str(APP/'ScriptPIE.exe'),'--smoke-test','--report',str(report)],cwd=ROOT/'build',env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=30)
verification={'exit_code':result.returncode,'files_verified':len(manifest),'location':str(APP),'PATH':env['PATH'],'report':report.read_text(encoding='utf-8') if report.exists() else '', 'stderr':result.stderr.decode('utf-8',errors='replace')}
(ROOT/'build/portable-verification.json').write_text(json.dumps(verification,indent=2,ensure_ascii=False),encoding='utf-8')
print(json.dumps(verification,indent=2,ensure_ascii=False))
sys.exit(result.returncode)
