#!/usr/bin/env python3
"""키 자세 ref_k{i} 와 ref_k{i+1} 사이 중간 자세를 ChatGPT 한 장씩 → ref_m{i}.png (한 주기 12장 = k0 m0 k1 m1 …)
  python3 tools/rig_inbetween_queue.py   (nds 에서, 이미 있으면 건너뜀)"""
import os, subprocess
NEAR = ['앞으로 뻗어 막 착지한 다리', '몸 밑 디딤 다리', '뒤로 뻗어 차고 나가는 다리',
        '뒤에서 뒤꿈치가 올라간 다리', '접힌 채 몸 밑을 지나 앞으로 나오는 다리', '앞으로 내려 착지하려는 다리']
ARM = ['뒤', '몸 옆(뒤→앞)', '앞', '앞', '몸 옆(앞→뒤)', '뒤']
for i in range(6):
    j = (i + 1) % 6; out = f'art/rig/redraw/ref_m{i}.png'
    if os.path.exists(out): continue
    msg = (f'첨부 1 = 캐릭터·비율 기준(8.5등신). 첨부 2 = 달리기 자세 A, 첨부 3 = 바로 다음 자세 B (둘 다 같은 캐릭터). '
           f'A 와 B 의 정확히 한가운데 순간의 자세를 같은 캐릭터·같은 화풍·같은 크기로 한 명만 그려 주세요. 겹치기·잔상·늘이기가 아닌 실제 관절 중간 자세. '
           f'가장 중요: 화면 쪽 다리(다른 다리 앞에 겹쳐 보이는 다리)는 A 의 "{NEAR[i]}"에서 B 의 "{NEAR[j]}"로 가는 중간, '
           f'화면 쪽 팔은 A 에서 {ARM[i]}, B 에서 {ARM[j]} 사이. 반대쪽 팔다리가 같이 나간다. 상체 기울기·팔꿈치 굽힘은 A·B 와 비슷하게. '
           f'해부학 정확히(팔 2·다리 2·손 2), 손은 몸에 닿지 않게, 점프하듯 뜨지 않게. 순백 배경, 그림자·글자 없음.')
    print(i, flush=True)
    subprocess.run(['python3', '-u', 'tools/gpt/gpt_edit.py', f'art/rig/parts/base_side_2.png,art/rig/redraw/ref_k{i}.png,art/rig/redraw/ref_k{j}.png', msg, out])
    print('받음', out, os.path.exists(out), flush=True)
