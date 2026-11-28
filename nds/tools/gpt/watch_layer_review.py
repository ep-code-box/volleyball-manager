#!/usr/bin/env python3
"""전체 생성 후보의 수량·파일 검사·확대 검토 목록을 주기적으로 갱신한다. 승인·원화 수정은 하지 않는다."""
import argparse
from collections import Counter
from datetime import datetime,timezone
import hashlib
import html
import json
from pathlib import Path
import time

import numpy as np
from PIL import Image

from layer_batch import DEFAULT_OUT,atomic_json,load,job_status,target


KIND={'reference':'공통 기준','body':'기존 자세 몸체','cheer':'만세 몸체','hifive':'하이파이브 몸체','hair':'머리 부품','inbetween':'몸체 중간','hair_between':'머리 중간','occlusion':'팔 가림 마스크'}


def inspect(path,job,folder,by_id,output):
    raw=np.array(Image.open(path).convert('RGBA'));rgb=raw[...,:3];a=raw[...,3];issues=[]
    if job['kind'] in ('hair','hair_between'):
        if a.min()==255:issues.append('투명 배경 없음')
        visible=a>128
        skin=(rgb[...,0]>150)&(rgb[...,0]>rgb[...,1]*1.05)&(rgb[...,0].astype(int)-rgb[...,2]>20)&visible
        if skin.sum()>max(30,visible.sum()*.01):issues.append('머리 부품에 피부색 잔류 의심')
    if job['kind']=='occlusion':
        source=target(folder,by_id[job['dependencies'][0]]['output'])
        if Image.open(source).size!=(raw.shape[1],raw.shape[0]):issues.append('몸체와 캔버스 크기 다름')
        if a.min()!=255:issues.append('마스크가 불투명하지 않음')
        if np.mean(rgb.max(2)-rgb.min(2)>8)>.001:issues.append('흑백 마스크에 색이 있음')
        gray=rgb[...,0]
        if np.mean((gray>8)&(gray<247))>.01:issues.append('마스크에 회색·그림 잔류 의심')
    if job['kind'] in ('body','cheer','hifive','inbetween'):
        if a.min()==255:
            white=rgb.min(2)>244
            if np.mean(np.r_[white[0],white[-1],white[:,0],white[:,-1]])<.95:issues.append('몸체 배경·가장자리 수동 확인 필요')
        else:
            if np.any(a[[0,-1],:]>16) or np.any(a[:,[0,-1]]>16):issues.append('몸체가 캔버스 가장자리에 닿음')
    image=Image.fromarray(raw);image.thumbnail((220,220))
    canvas=Image.new('RGBA',(220,220),'#d9dce2');canvas.alpha_composite(image,((220-image.width)//2,(220-image.height)//2))
    name=hashlib.sha256(job['id'].encode()).hexdigest()[:20]+'.png';canvas.convert('RGB').save(output/'thumbs'/name)
    return {'issues':issues,'size':[raw.shape[1],raw.shape[0]],'thumbnail':'thumbs/'+name}


def update(folder):
    folder,plan,state=load(folder);output=folder/'review/full';(output/'thumbs').mkdir(parents=True,exist_ok=True)
    cache_path=output/'checks.json';checks=json.loads(cache_path.read_text()) if cache_path.exists() else {}
    by_id={j['id']:j for j in plan['jobs']};memo={};rows=[];counts=Counter();ready=[]
    for job in plan['jobs']:
        status=job_status(folder,job,state,by_id,memo);counts[status]+=1
        row={'job':job['id'],'kind':job['kind'],'status':status,'selected_for_game':False}
        if status=='candidate':
            receipt=state['jobs'][job['id']];sha=receipt['output_sha256'];old=checks.get(job['id'],{})
            if old.get('sha256')!=sha:
                checked=inspect(target(folder,job['output']),job,folder,by_id,output);checks[job['id']]=dict(checked,sha256=sha)
            row.update(checks[job['id']]);row['file']='../../'+job['output'];ready.append(row)
        rows.append(row)
    stamp=datetime.now(timezone.utc).isoformat()
    policy_path=folder/'generation_policy.json'
    policy=json.loads(policy_path.read_text()) if policy_path.exists() else {}
    required=set(policy.get('required_jobs',[j['id'] for j in plan['jobs']]))
    required_ready=sum(r['status']=='candidate' for r in rows if r['job'] in required)
    report={'required_count':len(required),'required_candidates':required_ready,'preserved_candidates':counts['candidate'],'updated_utc':stamp,'plan_count':len(rows),'status_counts':dict(counts),'manual_review_passed':0,'installed_for_game':0,
            'note':'생성 후보 수와 완성·합격 수는 다르다. 아래 파일 검사는 관절·화풍·손 접촉·비율 검사와 사용자 선택을 대신하지 않는다.','jobs':rows}
    atomic_json(cache_path,checks);atomic_json(output/'report.json',report)
    cards=[]
    for row in ready:
        issue=' · '.join(row['issues']) or '파일 조건 검사 완료 · 원화·관절 검토 대기'
        cards.append('<article><a href="'+html.escape(row['file'],quote=True)+'"><img loading="lazy" src="'+row['thumbnail']+'" alt="후보 원화"></a><b>'+html.escape(row['job'])+'</b><p>'+html.escape(KIND.get(row['kind'],row['kind']))+' · '+str(row['size'][0])+'×'+str(row['size'][1])+'</p><p class="'+('bad' if row['issues'] else '')+'">'+html.escape(issue)+'</p></article>')
    page='''<!doctype html>
<html lang="ko">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta http-equiv="refresh" content="60">
<title>전체 스프라이트 제작 검토</title>
<style>body{font:16px -apple-system,sans-serif;background:#eef0f4;color:#17202d;margin:24px}main{max-width:1200px;margin:auto}.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(220px,1fr));gap:16px}article{background:white;border-radius:8px;padding:10px;overflow-wrap:anywhere}img{width:100%;max-width:220px}b{display:block}p{line-height:1.5}.bad{color:#a22626}.notice{background:#fff1d6;padding:16px}</style>
<main>
<h1>전체 스프라이트 제작 검토</h1>
<p class="notice">필수 후보 __REQUIRED_READY__ / __REQUIRED_TOTAL__ · 전체 보존 후보 __CANDIDATE__ · 수동 검토 합격 0 · 게임 적용 0<br>생성 후보는 완성 원화가 아닙니다. 화풍·팔다리·몸 비율·손 접촉·팔 가림을 검토한 뒤 선택해야 합니다.</p>
<p>갱신 시각(세계 표준시): __STAMP__ · 페이지는 60초마다 갱신됩니다.</p>
<div class="grid">__CARDS__</div>
</main>
</html>'''.replace('__REQUIRED_READY__',str(required_ready)).replace('__REQUIRED_TOTAL__',str(len(required))).replace('__CANDIDATE__',str(counts['candidate'])).replace('__TOTAL__',str(len(rows))).replace('__STAMP__',stamp).replace('__CARDS__',''.join(cards))
    (output/'index.html').write_text(page)
    print(f'전체 검토 갱신: 생성 후보 {counts["candidate"]}/{len(rows)}, 파일 문제 {sum(bool(r.get("issues")) for r in ready)}건',flush=True)


def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--out',type=Path,default=DEFAULT_OUT);parser.add_argument('--watch',action='store_true');args=parser.parse_args()
    while True:
        try:update(args.out)
        except (OSError,ValueError) as exc:
            if not args.watch:raise
            print(f'검토 갱신 보류: {exc}',flush=True)
        if not args.watch:break
        time.sleep(30)


if __name__=='__main__':main()
