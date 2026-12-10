"""Verify the staged Windows runtime with CTest and the IDE smoke test."""
from pathlib import Path
import json
import os
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build'
CTEST = Path(r'C:\MinGW_64\bin\ctest.exe')
TIMEOUT = 40


def run_ctest(env):
    junit = BUILD / 'verification-ctest.xml'
    junit.unlink(missing_ok=True)
    result = subprocess.run([
        str(CTEST), '--test-dir', str(BUILD), '--output-on-failure',
        '--timeout', str(TIMEOUT), '--output-junit', str(junit), '--no-tests=error',
    ], cwd=ROOT, env=env)
    report = []
    if junit.exists():
        for case in ET.parse(junit).iter('testcase'):
            failure = case.find('failure')
            status = case.get('status')
            # JUnit exposes the CTest verdict, not the executable's exit code.
            report.append({
                'name': case.attrib['name'], 'exit_code': int(status != 'run' or failure is not None),
                'stdout': case.findtext('system-out', ''),
                'stderr': failure.get('message', '') if failure is not None else '',
            })
    if not report or (result.returncode and all(item['exit_code'] == 0 for item in report)):
        report.append({'name': 'ctest', 'exit_code': result.returncode or 1,
                       'stdout': '', 'stderr': 'CTest did not produce complete, successful test results.'})
    return report


def run_smoke(env, name, flag, report_name):
    path = BUILD / report_name
    path.unlink(missing_ok=True)
    options = dict(cwd=ROOT, env=env, capture_output=True, timeout=TIMEOUT,
                   encoding='utf-8', errors='replace')
    command = [str(BUILD / 'bin/ScriptPIE.exe'), flag, '--report', str(path)]
    try:
        result = subprocess.run(command, **options)
    except subprocess.TimeoutExpired:
        return {'name': name, 'exit_code': 1, 'stdout': '', 'stderr': 'IDE smoke test timed out.'}
    item = {'name': name, 'exit_code': result.returncode,
            'stdout': result.stdout, 'stderr': result.stderr}
    if path.exists():
        item['report'] = path.read_text(encoding='utf-8')
    elif result.returncode == 0:
        item['exit_code'] = 1
        item['stderr'] += 'IDE smoke test did not write a report.'
    return item


if __name__ == '__main__':
    subprocess.run([sys.executable, str(ROOT / 'scripts/package.py'), '--dev'], check=True)
    env = dict(os.environ)
    windows = Path(env.get('SystemRoot', r'C:\Windows'))
    env['PATH'] = os.pathsep.join(map(str, (windows / 'System32', windows)))
    for name in ('QT_PLUGIN_PATH', 'QT_QPA_PLATFORM_PLUGIN_PATH', 'QT_QPA_PLATFORM'):
        env.pop(name, None)
    report = run_ctest(env)
    report.append(run_smoke(env, 'ide_smoke', '--smoke-test', 'smoke-result.txt'))
    report.append(run_smoke(env, 'project_code_smoke', '--project-code-smoke', 'project-code-smoke.txt'))
    text = json.dumps(report, indent=2, ensure_ascii=False)
    (BUILD / 'verification.json').write_text(text, encoding='utf-8')
    print(text)
    sys.exit(int(any(item['exit_code'] != 0 for item in report)))
