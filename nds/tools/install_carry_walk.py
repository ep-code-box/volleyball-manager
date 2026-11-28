#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""승인된 일반 걷기·공 들고 걷기 8장을 관절·손 기준점과 함께 선수 세트에 연결한다."""
from pathlib import Path
import argparse,json,shutil
import numpy as np
from PIL import Image
import mkanim
ROOT=Path(__file__).resolve().parents[1]

def install(folder,hair,source,kind='carry'):
    prefix='WALK' if kind=='walk' else 'CARRY'
    metrics=json.loads((folder/'body_size_ref.json').read_text())
    art=ROOT/f'art/gpt_h{hair}';sizes=json.loads((art/'body_size.json').read_text())
    layout=json.loads((ROOT/'tools/sprite_layout.json').read_text())
    st=next(s for s in layout['sets'] if s['art']==f'gpt_h{hair}')
    frames={f['name']:f for f in st['frames']}
    cycle_size=float(np.median([metrics['size'][f'M{prefix}{i}'] for i in range(8)]))
    for i in range(8):
        name=f'{prefix}{i}';src=f'M{prefix}{i}';path=folder/f'{src}.png'
        shutil.copy2(path,art/f'{name}.png')
        # 같은 인물의 한 보행 주기는 뼈 길이 중앙값 하나로 변환해 걸음마다 확대율이 흔들리지 않게 한다.
        sizes['size'][name]=cycle_size;sizes['raw'][name]=metrics['raw'][src]
        pts=metrics['points'][src];hips=[pts[k] for k in (8,11) if pts[k]]
        if not hips:raise ValueError(src+' 엉덩이 관절 부족')
        rgb=np.asarray(Image.open(path).convert('RGB'));mkanim.XLMODE=mkanim.STYLE3=True
        mask=mkanim.biggest_component(~mkanim.bg_mask(rgb));y,x=np.nonzero(mask)
        height=y.max()-y.min()+1
        # 허리 앞 손 받침을 찾고 공 반지름만큼 위에 중심을 둔다. 발끝은 탐색에서 제외한다.
        band=mask.copy();band[:round(y.min()+height*0.30)]=False;band[round(y.min()+height*0.52):]=False
        yy,xx=np.nonzero(band);right=xx.max();palm=float(np.median(yy[xx>=right-5]))
        hand=[float(right-height*0.04),palm-height*0.045]
        f=frames.get(name)
        if f is None:f=dict(name=name,box=[0,0,96,112],meta=[48,20,0,48,48,20]);st['frames'].append(f)
        f.update(anchor_x=sum(p[0] for p in hips)/len(hips),head_xy=pts[0],hand_mode='forward',motion_source=source,motion_cell=i+1)
        if kind=='carry':f['hand_xy']=hand
        else:
            # 보행의 가장 앞 피부를 찾으면 정강이가 손으로 잡힐 수 있어 실제 손목·팔꿈치를 사용한다.
            wrists=[k for k in (4,7) if pts[k] and pts[k-1]]
            if not wrists:raise ValueError(src+' 손목 관절 부족')
            k=max(wrists,key=lambda k:pts[k][0]);wrist=pts[k];elbow=pts[k-1]
            f['hand_xy']=[wrist[d]+0.18*(wrist[d]-elbow[d]) for d in range(2)]
    (art/'body_size.json').write_text(json.dumps(sizes,ensure_ascii=False,indent=1)+'\n')
    (ROOT/'tools/sprite_layout.json').write_text(json.dumps(layout,ensure_ascii=False,indent=2)+'\n')
    print('일반 걷기 연결' if kind=='walk' else '공 들고 걷기 연결',hair,'8장')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('folder',type=Path);p.add_argument('--hair',type=int,required=True);p.add_argument('--source',required=True);p.add_argument('--kind',choices=['carry','walk'],default='carry');a=p.parse_args();install(a.folder,a.hair,a.source,a.kind)
