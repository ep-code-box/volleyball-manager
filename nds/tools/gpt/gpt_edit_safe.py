#!/usr/bin/env python3
"""기존 편집 도구를 보존하면서 새 대화 이동만 Safari 기본 명령으로 바꿔 실행한다."""
from pathlib import Path
import json
import sys


def main():
    destination=Path(sys.argv[-1]).resolve()
    folder=destination.parents[2]
    policy=folder/'generation_policy.json'
    if policy.exists():
        settings=json.loads(policy.read_text())
        if settings.get('generation_enabled') is False:
            print('기존 원화 재사용 검증을 위해 신규 생성 요청 차단',flush=True)
            raise SystemExit(75)
        plan=json.loads((folder/'plan.json').read_text())
        matching=[j for j in plan['jobs'] if (folder/j['prompt']).read_text()==sys.argv[2]]
        if not matching or any(j['id'] not in settings['required_jobs'] for j in matching):
            print('필수 생성 범위 밖 작업: 새 그림 요청 없이 큐 전환',flush=True)
            raise SystemExit(75)
    original=Path(__file__).with_name('gpt_edit.py')
    source=original.read_text()
    old='    osa(\'location.href="https://chatgpt.com/";"ok"\'); time.sleep(10)'
    replacement='''    navigation = subprocess.run(['osascript', '-e', 'tell application "Safari" to set URL of current tab of front window to "https://chatgpt.com/"'], capture_output=True, text=True, timeout=30)
    if navigation.returncode:
        raise SystemExit('새 대화 주소 이동 실패: '+navigation.stderr[:300])
    time.sleep(10)'''
    if source.count(old)!=1:
        raise SystemExit('기존 편집 도구의 이동 코드가 바뀜. 호환성 확인 필요')
    code=compile(source.replace(old,replacement),str(original),'exec')
    exec(code,{'__name__':'__main__','__file__':str(original)})


if __name__=='__main__':main()
