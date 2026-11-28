#!/usr/bin/env python3
"""전체 배치의 달리기 키를 실제 엔진 순서·이동 거리에 맞춘다. 진행 중인 생성과 동시 변경은 거부한다."""
import argparse
from datetime import datetime,timezone
import json
from pathlib import Path

import layer_batch as batch
import motion_detail


def reconcile(folder):
    with batch.safari_lock():
        folder,plan,state=batch.load(folder)
        detail=json.loads((folder/'motion_detail.json').read_text())
        fresh,jobs,prompts,hooks=motion_detail.build_detail(batch.ROOT,plan,detail['samples_per_interval'],batch.COMMON,batch.BODY_RULE)
        current={t['id']:t for t in detail['tracks']};new={t['id']:t for t in fresh['tracks']}
        for name,track in current.items():
            if name!='run' and track['nodes']!=new[name]['nodes']:
                raise ValueError(f'달리기 이외의 동작 시간도 바뀜. 별도 검토 필요: {name}')
        if current['run']==new['run']:
            print('달리기 키가 이미 실제 엔진 순서와 일치함');return
        old_ids={f['job'] for f in current['run']['frames'] if f['generated']}
        new_ids={f['job'] for f in new['run']['frames'] if f['generated']}
        elsewhere={f['job'] for track in detail['tracks'] if track['id']!='run' for f in track['frames']}
        obsolete=old_ids-new_ids-elsewhere
        obsolete|={'occlusion/'+key.split('/')[-1] for key in obsolete}
        by={j['id']:j for j in plan['jobs']}
        if any(set(j['dependencies'])&obsolete for j in plan['jobs'] if j['id'] not in obsolete):
            raise ValueError('교체할 중간 자세를 다른 작업이 참조함')
        archive=folder/'archive'/('run_order_'+datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%SZ'));archive.mkdir(parents=True)
        receipts={}
        for key in obsolete:
            job=by[key];path=batch.target(folder,job['output'])
            if path.exists():
                saved=archive/job['output'];saved.parent.mkdir(parents=True,exist_ok=True);path.replace(saved)
            receipts[key]={'job':job,'receipt':state['jobs'].pop(key,None)}
        batch.atomic_json(archive/'replaced_jobs.json',receipts)
        plan['jobs']=[j for j in plan['jobs'] if j['id'] not in obsolete]
        kept={j['id'] for j in plan['jobs']}
        needed=new_ids|{'occlusion/'+key.split('/')[-1] for key in new_ids}
        added=[j for j in jobs if j['id'] in needed and j['id'] not in kept]
        plan['jobs'].extend(added)
        for job in added:
            path=batch.target(folder,job['prompt']);path.parent.mkdir(parents=True,exist_ok=True);path.write_text(prompts[job['prompt']])
        attachment=json.loads((folder/'attachment_hooks.json').read_text())
        for key in obsolete:
            if key.startswith('inbetween/'):attachment['poses'].pop(key.split('/')[-1],None)
        for key,value in hooks.items():
            if 'inbetween/'+key in needed and key not in attachment['poses']:attachment['poses'][key]=value
        detail['tracks']=[new['run'] if t['id']=='run' else t for t in detail['tracks']]
        detail['engine_sources']=fresh['engine_sources']
        detail.setdefault('reconciliations',[]).append({'type':'run_order','old_nodes':current['run']['nodes'],'new_nodes':new['run']['nodes'],
            'reason':'실제 RUN0→RUN4→RUN1→RUN2→RUN5→RUN3 순서·한 주기 2.28m 반영','archive':str(archive.relative_to(folder))})
        batch.atomic_json(folder/'plan.json',plan);batch.atomic_json(folder/'state.json',state)
        batch.atomic_json(folder/'motion_detail.json',detail);batch.atomic_json(folder/'attachment_hooks.json',attachment)
        print(f'달리기 순서 수정: 기존 작업 {len(obsolete)}건 보관, 새 중간·마스크 {len(added)}건 추가')


def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--out',type=Path,default=batch.DEFAULT_OUT);args=parser.parse_args();reconcile(args.out)


if __name__=='__main__':main()
