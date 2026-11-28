#!/usr/bin/env python3
"""새 몸체를 오프라인 관절 검출기로 측정한다. 값은 검토 제안이며 자동 승인·게임 적용하지 않는다."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import sys
import time

import numpy as np
from PIL import Image,ImageDraw
from controlnet_aux import OpenposeDetector

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from build_sprite_attachments import body_alpha,bounds
from layer_batch import DEFAULT_OUT,atomic_json


def bones(points):
    result={}
    for name,pairs in {'torso':[(1,8),(1,11)],'thigh':[(8,9),(11,12)],'shin':[(9,10),(12,13)]}.items():
        lengths=[math.dist(points[a],points[b]) for a,b in pairs if points[a] and points[b]]
        if lengths:result[name]=max(lengths)
    return result


def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--out',type=Path,default=DEFAULT_OUT);parser.add_argument('--watch',action='store_true');args=parser.parse_args()
    folder=args.out.resolve();output=folder/'review/geometry';output.mkdir(parents=True,exist_ok=True)
    cache_path=output/'landmarks.json';data=json.loads(cache_path.read_text()) if cache_path.exists() else {}
    detector=OpenposeDetector.from_pretrained('lllyasviel/Annotators')
    while True:
        state=json.loads((folder/'state.json').read_text())['jobs'];plan=json.loads((folder/'plan.json').read_text())
        for job in plan['jobs']:
            key=job['id'];receipt=state.get(key,{})
            if receipt.get('state')!='candidate' or not (key=='reference/body' or job['kind'] in ('body','cheer','hifive','inbetween')):continue
            path=folder/job['output'];stat=path.stat();previous=data.get(key,{})
            if previous.get('sha256')==receipt.get('output_sha256') and previous.get('mtime_ns')==stat.st_mtime_ns:continue
            sha=hashlib.sha256(path.read_bytes()).hexdigest()
            if sha!=receipt.get('output_sha256'):continue
            raw=np.array(Image.open(path).convert('RGBA'));rgb=raw[...,:3];h,w=rgb.shape[:2]
            try:
                people=detector.detect_poses(rgb)
                detected=max(people,key=lambda p:sum(k is not None for k in p.body.keypoints)) if people else None
                points=[None if k is None else [float(k.x*w),float(k.y*h)] for k in detected.body.keypoints] if detected else None
                measured=bones(points) if points else {}
                row={'sha256':sha,'mtime_ns':stat.st_mtime_ns,'size':[w,h],'points':points,'bones':measured,'qa_passed':False,'note':'관절 검출 보조값. 피부·장비·손끝·가림·원근 검토 필요'}
                if points and len(measured)==3:
                    row['bone_length_proposal']=sum(measured.values())
                    ear=points[16] or points[17]
                    row['head_pivot_proposal']=ear
                    row['hand_wrist_proposals']=[points[4],points[7]]
                    box=bounds(body_alpha(raw));feet=[points[i] for i in (10,13) if points[i]]
                    row['root_proposal']=[sum(p[0] for p in feet)/len(feet),box[3]] if feet else None
                image=Image.fromarray(rgb);draw=ImageDraw.Draw(image)
                if points:
                    for a,b in ((1,8),(1,11),(8,9),(9,10),(11,12),(12,13),(2,3),(3,4),(5,6),(6,7)):
                        if points[a] and points[b]:draw.line((tuple(points[a]),tuple(points[b])),fill=(0,120,255),width=3)
                    for i,p in enumerate(points):
                        if p:draw.ellipse((p[0]-4,p[1]-4,p[0]+4,p[1]+4),fill=(0,180,255))
                image.thumbnail((420,420));name=key.replace('/','_')+'.png';image.save(output/name);row['overlay']=name
                data[key]=row;atomic_json(cache_path,data)
                print(f'관절 측정: {key}, 검출 {sum(p is not None for p in points) if points else 0}/18 · 승인 없음',flush=True)
            except Exception as exc:
                data[key]={'sha256':sha,'mtime_ns':stat.st_mtime_ns,'error':str(exc),'qa_passed':False};atomic_json(cache_path,data)
                print(f'관절 측정 실패: {key} · 수동 검사 필요',flush=True)
        reference=data.get('reference/body',{}).get('bones',{})
        report=[]
        for key,row in data.items():
            relative={k:v/reference[k] for k,v in row.get('bones',{}).items() if reference.get(k)}
            report.append({'job':key,'sha256':row['sha256'],'relative_bones':relative,'requires_manual_review':True,
                'measurement_deviation':any(abs(v-1)>.06 for v in relative.values()),'error':row.get('error')})
        atomic_json(output/'report.json',{'note':'투영·관절 검출 오차가 있으므로 6% 차이도 원화 결함의 자동 판정은 아님. 모든 결과 미승인.','jobs':report})
        if not args.watch:break
        time.sleep(30)


if __name__=='__main__':main()
