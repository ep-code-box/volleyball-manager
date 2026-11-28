#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""선택한 중간 동작의 관절을 측정한다. 누운 자세는 세워 측정한 뒤 원본 좌표로 되돌린다."""
from pathlib import Path
import argparse,json,math
import numpy as np
from PIL import Image,ImageDraw
from controlnet_aux import OpenposeDetector

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('folder',type=Path);ap.add_argument('--reference',type=Path,required=True);a=ap.parse_args()
    ref=json.loads(a.reference.read_text());idle=ref['raw']['IDLE0'];det=OpenposeDetector.from_pretrained('lllyasviel/Annotators')
    segments={'torso':[(1,8),(1,11)],'thigh':[(8,9),(11,12)],'shin':[(9,10),(12,13)],'uarm':[(2,3),(5,6)],'head':[(0,1)]}
    result={'median_seg':ref['median_seg'],'raw':{},'size':{},'points':{},'rotation':{}}
    qc=a.folder/'bone_review';qc.mkdir(exist_ok=True)
    for path in sorted(a.folder.glob('M*.png')):
        original=Image.open(path).convert('RGB');rot=path.stem.startswith('MDIVE') and int(path.stem[-1])>=2
        im=original.transpose(Image.Transpose.ROTATE_90) if rot else original
        w,h=im.size;poses=det.detect_poses(np.asarray(im.resize((w*2,h*2),Image.Resampling.LANCZOS)))
        if not poses:raise ValueError(path.stem+' 관절 검출 실패')
        keys=max(poses,key=lambda p:sum(k is not None for k in p.body.keypoints)).body.keypoints
        points=[None if k is None else [k.x*w,k.y*h] for k in keys];raw={}
        for name,pairs in segments.items():
            lengths=[math.dist(points[x],points[y]) for x,y in pairs if points[x] and points[y]]
            if lengths:raw[name]=max(lengths)
        ratios=[raw[n]/idle[n] for n in ('torso','thigh','shin') if n in raw]
        if len(ratios)<2:raise ValueError(path.stem+' 몸통·다리 관절 부족')
        result['raw'][path.stem]=raw;result['size'][path.stem]=float(ref['size']['IDLE0']*np.percentile(ratios,75))
        if rot:points=[None if k is None else [original.width-k[1],k[0]] for k in points]
        result['points'][path.stem]=points;result['rotation'][path.stem]=90 if rot else 0
        annotated=original.copy();d=ImageDraw.Draw(annotated)
        for pairs in segments.values():
            for x,y in pairs:
                if points[x] and points[y]:d.line((tuple(points[x]),tuple(points[y])),fill='blue',width=3)
        for k in points:
            if k:d.ellipse((k[0]-3,k[1]-3,k[0]+3,k[1]+3),fill='red')
        annotated.save(qc/path.name);print(path.stem,'몸 크기',round(result['size'][path.stem],3),flush=True)
    (a.folder/'body_size_ref.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n')

if __name__=='__main__':main()
