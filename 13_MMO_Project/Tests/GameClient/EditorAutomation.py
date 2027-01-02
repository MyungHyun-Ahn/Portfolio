"""에디터 안에서 도는 C++ 자동화 시험(MMO.*)을 모두 돌린다. 소스에 선언했는데 돌지 않은 시험이 있어도 실패다."""
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from WorldEntryWire import EDITOR, ROOT


def declared_tests():
    sources = [path.read_text(encoding='utf-8-sig') for path in (ROOT / 'Client/MMO_Client/Source').rglob('*.cpp')]
    return {name for text in sources for name in re.findall(r'IMPLEMENT_\w+_AUTOMATION_TEST\(\s*\w+,\s*"([^"]+)"', text)}


def run(folder, *options):
    # 이펙트 에셋이 없으면 시험이 그 검사를 건너뛴다. -RequireSelectedSkillFx를 주면 건너뛰지 않고 실패한다.
    editor = subprocess.run([EDITOR, str(ROOT / 'Client/MMO_Client/MMO_Client.uproject'), '-ExecCmds=Automation RunTests MMO.;Quit', '-RequireSelectedSkillFx',
                             '-nullrhi', '-nosound', '-unattended', '-nop4', '-nosplash', f'-abslog={folder / "UE.log"}',
                             f'-ReportExportPath={folder / "report"}', *options], stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
    tests = json.loads((folder / 'report/index.json').read_text(encoding='utf-8-sig'))['tests']
    for test in tests:
        for event in (entry['event'] for entry in test['entries']):
            if event['type'] == 'Error':
                print(test['fullTestPath'], event['message'], flush=True)
    declared, passed = declared_tests(), {test['fullTestPath'] for test in tests if test['state'] == 'Success'}
    left = (declared | {test['fullTestPath'] for test in tests}) - passed
    assert declared and not left, f'failed or not run: {sorted(left)}'
    # 시험을 다 마치고 보고서를 남긴 뒤에 비정상으로 끝날 수도 있다.
    assert editor.returncode == 0, f'the editor ended with exit code {editor.returncode}'
    print(f'PASS {len(passed)} automation tests')


if __name__ == '__main__':
    if not __debug__:
        sys.exit('assertions required')
    out = ROOT / 'Build/Tests/EditorAutomation'
    out.mkdir(parents=True, exist_ok=True)
    run_folder = Path(tempfile.mkdtemp(prefix='run-', dir=out))
    print(run_folder, flush=True)
    run(run_folder)
