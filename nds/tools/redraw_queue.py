#!/usr/bin/env python3
"""기존 원화의 자세를 그대로, 기준 화풍 비율(8.5등신)로 다시 그리기 — 사파리 ChatGPT, 한 장씩.
  python3 -u tools/redraw_queue.py <세트(gpt_h0)> <출력폴더> 이름...   (이미 있는 그림은 건너뜀)
첨부: 1) 캐릭터·비율 기준 art/rig/parts/base_side_2.png  2) 그 동작의 기존 원화 (자세 원본)"""
import sys, os, subprocess, time
st, outd, names = sys.argv[1], sys.argv[2], sys.argv[3:]
os.makedirs(outd, exist_ok=True)
MSG = ('첨부 1 = 캐릭터·화풍·신체 비율 기준 (8.5등신: 작은 머리, 긴 다리, 늘씬하고 탄탄한 체형). '
       '첨부 2 = 게임에서 쓰는 동작 그림인데 머리가 크고 비율이 틀렸습니다. '
       '첨부 2 의 자세를 그대로 따라 첨부 1 의 캐릭터로 다시 그려 주세요: 몸의 방향(보는 쪽), 상체 기울기, 팔·다리 각도, '
       '화면 쪽·먼 쪽 팔다리의 앞뒤 겹침, 손 모양과 위치, 발 위치를 그대로. 바꿀 것은 비율(머리 작게, 팔다리 길게)과 캐릭터(첨부 1 의 얼굴·머리 모양)뿐. '
       '해부학 정확히: 팔 2개·다리 2개·손 2개. 복장은 첨부 1 과 같게(빨강·검정 민소매 글자 없음, 검정 스판, 흰 팔꿈치 보호대, 검정 무릎 보호대, 흰 양말·운동화). '
       '공·네트·바닥·그림자·글자 없음, 순백 배경, 한 명만, 전신이 잘리지 않게.')
for n in names:
    out = f'{outd}/{n}.png'
    if os.path.exists(out): print(n, '있음', flush=True); continue
    t0 = time.time()
    r = subprocess.run(['python3', '-u', 'tools/gpt/gpt_edit.py', f'art/rig/parts/base_side_2.png,art/{st}/{n}.png', MSG, out], capture_output=True, text=True)
    ok = os.path.exists(out)
    print(n, '받음' if ok else '실패', f'{time.time() - t0:.0f}초', '' if ok else (r.stdout + r.stderr)[-200:].replace('\n', ' '), flush=True)
