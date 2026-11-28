#!/usr/bin/env python3
"""기존 편집 도구를 보존하면서 새 대화 이동만 Safari 기본 명령으로 바꿔 실행한다."""
from pathlib import Path


def main():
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
