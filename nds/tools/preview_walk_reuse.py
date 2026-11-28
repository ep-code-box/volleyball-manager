#!/usr/bin/env python3
"""승인 걷기 원화만 사용한 관절 보간 실험. 게임 자료를 수정하지 않는다."""
import json
import hashlib
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.spatial import Delaunay
from scipy.ndimage import map_coordinates

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT/'nds/gfx/reuse_walk_trial'
PAIRS = [(1,2),(2,3),(3,4),(1,5),(5,6),(6,7),(1,8),(8,9),(9,10),(1,11),(11,12),(12,13)]


def target_pose(a, b, t):
    """각도를 보간하고 원본 뼈 길이를 유지한다. 머리는 강체 이동한다."""
    q = a.copy()
    q[1] = a[1]*(1-t)+b[1]*t
    for parent, child in PAIRS:
        u, v = a[child]-a[parent], b[child]-b[parent]
        angle = np.arctan2(u[1],u[0])
        delta = (np.arctan2(v[1],v[0])-angle+np.pi)%(2*np.pi)-np.pi
        q[child] = q[parent]+np.linalg.norm(u)*np.array([np.cos(angle+t*delta),np.sin(angle+t*delta)])
    for i in (0,14,16):q[i]=a[i]+q[1]-a[1]
    return q


def warp(im, a, q):
    """원본 한 장의 삼각 메시 변형. 반투명 합성은 하지 않는다."""
    # 머리와 머리카락 영역의 제어점은 목과 같은 양만 이동한다.
    head=np.array([(40,0),(120,0),(220,0),(310,0),(40,95),(120,95),(220,95),(310,95)],float)
    border=np.array([(0,0),(361,0),(0,542),(361,542),(0,270),(361,270)],float)
    valid=[i for i in range(14)]
    src=np.vstack([a[valid],head,border]); dst=np.vstack([q[valid],head+q[1]-a[1],border])
    tri=Delaunay(src)
    yy,xx=np.mgrid[:543,:362]; xy=np.stack([xx,yy],axis=-1)
    result=np.full((543,362,3),255,dtype=np.uint8)
    inverted=0
    for indices in tri.simplices:
        s,d=src[indices],dst[indices]
        sm=np.column_stack([s[1]-s[0],s[2]-s[0]])
        dm=np.column_stack([d[1]-d[0],d[2]-d[0]])
        if np.linalg.det(sm)*np.linalg.det(dm)<=0:
            inverted+=1
            continue
        lo=np.maximum(np.floor(d.min(axis=0)).astype(int),[0,0]);hi=np.minimum(np.ceil(d.max(axis=0)).astype(int),[361,542])
        if np.any(hi<lo):continue
        patch=xy[lo[1]:hi[1]+1,lo[0]:hi[0]+1]
        bary=(patch-d[0])@np.linalg.inv(dm).T
        mask=(bary[...,0]>=-1e-6)&(bary[...,1]>=-1e-6)&(bary.sum(axis=-1)<=1+1e-6)
        coords=s[0]+bary@sm.T
        sampled=np.stack([map_coordinates(im[...,c], [coords[...,1],coords[...,0]],order=1,mode='constant',cval=255) for c in range(3)],axis=-1)
        result[lo[1]:hi[1]+1,lo[0]:hi[0]+1][mask]=sampled[mask]
    return Image.fromarray(result),inverted


def main():
    OUT.mkdir(parents=True,exist_ok=True)
    folder=ROOT/'nds/art/incoming/walk8_20261128/measure_h1'
    data=json.loads((folder/'body_size_ref.json').read_text())['points']
    images=[];points=[];hashes={}
    for i in range(8):
        p=ROOT/f'nds/art/gpt_h1/WALK{i}.png'
        digest=hashlib.sha256(p.read_bytes()).hexdigest()
        assert digest==hashlib.sha256((folder/f'MWALK{i}.png').read_bytes()).hexdigest(), '측정 원본 불일치'
        hashes[p.name]=digest
        images.append(np.asarray(Image.open(p).convert('RGB')))
        points.append(np.array([v if v else [0,0] for v in data[f'MWALK{i}']],float))
    frames=[];rows=[];stats=[]
    for k in range(24):
        phase=k/3;left=int(phase); t=phase-left
        # 가까운 원본을 사용해 과도한 변형을 줄인다. 교체 경계도 검토 대상이다.
        source=left if t<=.5 else (left+1)%8
        other=(left+1)%8 if t<=.5 else left
        amount=t if t<=.5 else 1-t
        q=target_pose(points[source],points[other],amount)
        made,bad=warp(images[source],points[source],q)
        # 메시 뒤집힘이 있으면 원본으로 되돌리고 실패 수를 기록한다.
        if bad:made=Image.fromarray(images[source])
        original=Image.fromarray(images[left])
        pair=Image.new('RGB',(724,575),'white');pair.paste(original,(0,32));pair.paste(made,(362,32))
        draw=ImageDraw.Draw(pair);font=ImageFont.truetype('/System/Library/Fonts/AppleSDGothicNeo.ttc',18);draw.text((12,6),'기존 8장 재생',fill='black',font=font);draw.text((374,6),'기존 원화로 24단계 변형 시험',fill='black',font=font)
        frames.append(pair.resize((579,460)))
        if k in (1,4,7,10,13,16,19,22):rows.append(pair.resize((362,288)))
        error=max(abs(np.linalg.norm(q[c]-q[p])-np.linalg.norm(points[source][c]-points[source][p])) for p,c in PAIRS)
        stats.append({'step':k,'source':source,'inverted_triangles':bad,'fallback':bool(bad),'bone_length_error_px':float(error)})
    frames[0].save(OUT/'comparison.gif',save_all=True,append_images=frames[1:],duration=70,loop=0)
    sheet=Image.new('RGB',(362*4,288*2),'white')
    for i,row in enumerate(rows):sheet.paste(row,((i%4)*362,(i//4)*288))
    sheet.save(OUT/'comparison.png')
    (OUT/'report.json').write_text(json.dumps({'new_art':0,'source_hashes':hashes,'steps':stats,'game_installed':False,'limitations':['가림 순서 변화는 삼각 메시만으로 복원하지 못함','원본 교체 시 얼굴과 몸 윤곽 차이가 남을 수 있음','에뮬레이터 검증 전 검토용 실험']},ensure_ascii=False,indent=2)+'\n')
    print(json.dumps({'frames':len(frames),'fallbacks':sum(s['fallback'] for s in stats),'max_bone_error':max(s['bone_length_error_px'] for s in stats)},ensure_ascii=False))


if __name__=='__main__':main()
