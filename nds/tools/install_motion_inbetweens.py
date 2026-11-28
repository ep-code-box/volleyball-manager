#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""사용자가 선택한 동작 원화와 관절 측정값을 선수 세트·배치 입력에 연결한다."""
from pathlib import Path
import json,shutil,argparse
ROOT=Path(__file__).resolve().parents[1]
MAPPING={
 'dig':['DIG0','DIG_MID1','DIG_MID2','DIG1','DIG_FOLLOW','DIG_RECOVER'],
 'dive':['DIVE0','DIVE_PUSH','DIVE_FLIGHT','DIVE1','DIVE_LAND','DIVE2'],
 'set':['SET0','SET_RAISE','SET_CATCH','SET1','SET_FOLLOW','SET_RECOVER'],
 'block':['BLOCKREADY','BLOCK_CROUCH','BLOCK0','BLOCK1','BLOCK_FALL','BLOCK_LAND'],
 'spike':['BACKSWING','SPIKE_ELBOW','SPIKE_ACCEL','HIT','FOLLOW','SPIKE_LAND']}
PREFIX={'dig':'MDIG','dive':'MDIVE','set':'MSET','block':'MBLOCK','spike':'MSPIKE'}

def install(folder,hair):
    folder=folder.resolve()
    metrics=json.loads((folder/'body_size_ref.json').read_text());art=ROOT/f'art/gpt_h{hair}'
    old=json.loads((art/'body_size.json').read_text());layout_path=ROOT/'tools/sprite_layout.json';layout=json.loads(layout_path.read_text());st=next(s for s in layout['sets'] if s['art']==f'gpt_h{hair}')
    indexed={f['name']:f for f in st['frames']}
    for key,names in MAPPING.items():
        for i,name in enumerate(names):
            src=PREFIX[key]+str(i);shutil.copy2(folder/f'{src}.png',art/f'{name}.png')
            old['size'][name]=metrics['size'][src];old['raw'][name]=metrics['raw'][src]
            if name not in indexed:
                frame=dict(name=name,box=[0,0,96,112],meta=[48,20,0,48,48,20]);st['frames'].append(frame);indexed[name]=frame
            frame=indexed[name];pts=metrics['points'][src]
            feet=[pts[k] for k in (10,13) if pts[k]]
            if key=='dive' and i>=2:feet=[pts[k] for k in (8,11) if pts[k]] or feet
            frame['anchor_x']=sum(p[0] for p in feet)/len(feet) if feet else 270
            if pts[0]:frame['head_xy']=pts[0]
            frame['hand_mode']='up' if key in ('set','block','spike') else 'forward'
            frame['motion_source']=f'art/incoming/motion_inbetweens_20261128/{key}_preview.png' if hair==1 else f'art/incoming/motion_inbetweens_20261128/hair{hair}_motion30.png'
            frame['motion_cell']=i+1 if hair==1 else list(MAPPING).index(key)*6+i+1
    (art/'body_size.json').write_text(json.dumps(old,ensure_ascii=False,indent=1)+'\n');layout_path.write_text(json.dumps(layout,ensure_ascii=False,indent=2)+'\n')
    print('설치',hair,'30프레임, 전체',len(st['frames']))

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('folder',type=Path);ap.add_argument('--hair',type=int,required=True);a=ap.parse_args();install(a.folder,a.hair)
