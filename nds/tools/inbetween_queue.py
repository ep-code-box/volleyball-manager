#!/usr/bin/env python3
"""두 프레임 사이의 중간 자세 그리기 — 사파리 ChatGPT, 한 장씩 (프레임 사이 간격이 넓어 동작이 튀는 곳)
  python3 -u tools/inbetween_queue.py <세트(gpt_r0)> <출력폴더> 앞:뒤[:이름] ...   (이미 있으면 건너뜀)
이름을 안 주면 '앞_뒤'. 첨부: 1) 캐릭터 기준 base_side_2  2) 앞 프레임  3) 뒤 프레임"""
import sys, os, subprocess, time
st, outd, pairs = sys.argv[1], sys.argv[2], sys.argv[3:]
os.makedirs(outd, exist_ok=True)
MSG = ('첨부 1 = 캐릭터·화풍·신체 비율 기준(8.5등신). 첨부 2 와 첨부 3 = 게임 애니메이션에서 이어지는 두 프레임입니다. '
       '두 프레임 사이가 너무 벌어져 동작이 튀어서, 그 사이에 들어갈 정확히 중간 자세 한 장이 필요합니다. '
       '첨부 2 에서 첨부 3 으로 가는 움직임의 절반 지점: 몸 방향(보는 쪽)은 같게, 상체 기울기·팔·다리 각도는 두 그림의 중간, '
       '화면 쪽·먼 쪽 팔다리의 앞뒤 겹침이 두 그림과 이어지게(왼팔·오른팔, 왼다리·오른다리를 바꾸지 말 것). '
       '캐릭터·비율·화풍·선 굵기·채색은 첨부 2·3 과 똑같이, 사람 크기도 같게. 해부학 정확히: 팔 2개·다리 2개·손 2개. '
       '복장(빨강·검정 민소매 글자 없음, 검정 스판, 흰 팔꿈치 보호대, 검정 무릎 보호대, 흰 양말·운동화). '
       '공·네트·바닥·그림자·글자 없음, 순백 배경, 한 명만, 전신이 잘리지 않게.')
for p in pairs:
    a, b, *nm = p.split(':')
    n = nm[0] if nm else f'{a}_{b}'
    out = f'{outd}/{n}.png'
    if os.path.exists(out): print(n, '있음', flush=True); continue
    t0 = time.time()
    r = subprocess.run(['python3', '-u', 'tools/gpt/gpt_edit.py', f'art/rig/parts/base_side_2.png,art/{st}/{a}.png,art/{st}/{b}.png', MSG, out],
                       capture_output=True, text=True, env={**os.environ, 'NEWCHAT': '1'})
    ok = os.path.exists(out)
    print(n, '받음' if ok else '실패', f'{time.time() - t0:.0f}초', '' if ok else (r.stdout + r.stderr)[-200:].replace('\n', ' '), flush=True)
