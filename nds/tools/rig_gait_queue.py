#!/usr/bin/env python3
"""v0.3.0 달리기 한 주기 12장: 리그 밑그림 + 프레임별 팔다리·가림 설명 → ChatGPT(사파리) 한 장씩. nds 에서
  python3 tools/rig_gait_queue.py <밑그림 저장 폴더>   (이미 있는 그림은 건너뜀)
"""
# 반주기 6장을 한 장씩: 밑그림 + 프레임별 팔다리·가림 설명 → ChatGPT → nds/art/rig/redraw/gait_f{k}.png
import sys, math, subprocess, os, numpy as np
sys.path.insert(0,'tools'); import rig_proto as R
from PIL import Image
S=sys.argv[1]; keys,bob=R.gait_keys(); W,H=R.meta['size']; gb=R.J['ankB'][1]; cx=R.J['hip'][0]+350
LEG=['앞발 뒤꿈치로 막 착지, 무릎 살짝 굽힘','디딤발에 체중이 실려 무릎 약 40° 굽힘(몸이 가장 낮음)','디딤발로 바닥을 차고 나가며 다리가 뒤로 거의 펴짐',
     '두 발 모두 공중, 찬 다리는 뒤에서 무릎 굽혀 따라옴','두 발 모두 공중, 뒷다리 뒤꿈치가 엉덩이 쪽으로 높이 올라감','두 발 모두 공중, 앞다리를 뻗어 착지 준비']
def arm_desc(ua, el, near):
    pos = '앞 끝(주먹이 턱 앞 높이)' if ua > 30 else '앞쪽' if ua > 10 else '엉덩이 옆을 지나는 중' if ua > -15 else '뒤쪽' if ua > -35 else '뒤 끝'
    elb = '많이 굽힘' if el > 90 else '거의 폄' if el < 45 else '알맞게 굽힘'
    vis = ('화면 쪽 팔이라 어깨부터 손까지 다 보이고 몸통 위에 겹쳐 그림' if near else
           ('먼 쪽 팔이라 어깨·위팔은 몸통에 가려지고 아래팔·주먹만 가슴 너머 앞에 보임' if ua > 10 else
            '먼 쪽 팔이라 몸통에 거의 가려지고 손끝만 살짝 보이거나 안 보임' if ua > -15 else
            '먼 쪽 팔이라 어깨는 가려지고 팔꿈치·손이 등 뒤로 보임'))
    return f'{pos}, 팔꿈치 {elb}, {vis}'
deg=math.degrees
for k in range(12):
    out=f'art/rig/redraw/gait_f{k}.png'
    if os.path.exists(out): continue
    t=k/12; A,b=R.interp(keys,bob,t)
    c=Image.new('RGBA',(W+700,H),(255,255,255,255)); R.pose(c,A,np.array([cx,gb-b-(R.J['hipB'][1]-R.J['hip'][1])]))
    g=f'{S}/guide_f{k}.png'; c.convert('RGB').crop((cx-700,0,cx+700,H)).resize((1024,1124)).save(g)
    nua=90-deg(A['nuarm']); nel=(90-deg(A['nfarm']))-nua; fua=90-deg(A['fuarm']); fel=(90-deg(A['ffarm']))-fua
    nth=90-deg(A['nthigh']); legs=LEG[k % 6] + (' — 화면 쪽 다리가 앞' if nth>0 else ' — 화면 쪽 다리가 뒤')
    fth=90-deg(A['fthigh'])
    top=f"가장 중요(반드시 지킬 것): 화면 쪽 다리(허벅지가 다른 다리 앞에 겹쳐 보이는 다리)는 {'앞' if nth>fth else '뒤'}, 화면 쪽 팔(어깨가 몸통 위로 보이는 팔)은 {'앞' if nua>fua else '뒤'}. 반대쪽 팔다리가 같이 나간다. "
    msg=(top+f'첨부 1 = 캐릭터·비율 기준(8.5등신, 머리 키우지 말 것). 첨부 2 = 달리기 한 순간의 자세 밑그림(오려 붙인 인형). '
         f'첨부 2 의 자세를 그대로, 첨부 1 의 캐릭터로 한 명만 크게, 앞서 그린 달리기 그림과 같은 화풍·볼륨으로 완성해 주세요. '
         f'다리: {legs}. 화면 쪽 팔: {arm_desc(nua,nel,True)}. 먼 쪽 팔: {arm_desc(fua,fel,False)}. '
         f'반대쪽 팔다리가 같이 나간다(화면 쪽 다리가 앞이면 화면 쪽 팔은 뒤). 해부학 정확히: 팔 2개·다리 2개·손 2개, 가볍게 쥔 주먹. '
         f'팔이 몸통 윤곽을 뭉개지 않게, 작게 줄여도 상체·팔·다리가 분명히 읽히게. 상체 약 14° 앞숙임, 시선 앞. 같은 복장. 순백 배경, 그림자·바닥·글자 없음.')
    print(k, msg, flush=True)
    subprocess.run(['python3','-u','tools/gpt/gpt_edit.py',f'art/rig/parts/base_side_2.png,{g}',msg,out])
    print('받음', out, os.path.exists(out), flush=True)
