#!/usr/bin/env python3
"""실행 중인 전체 배치 종료 뒤 달리기 순서 교정·보강·전체 검토 생성을 잇는다. 승인·게임 적용 없음."""
import argparse
import json
import os
import fcntl
from pathlib import Path
import subprocess
import time
from datetime import datetime,timezone

import layer_batch as batch
from reconcile_run_motion import reconcile


def process_identity(pid):
    result=subprocess.run(['ps','-p',str(pid),'-o','lstart=','-o','command='],capture_output=True,text=True)
    return result.stdout.strip() if result.returncode==0 else ''


def ensure_generation(folder,status_path,phase,max_waits):
    waits=0
    while True:
        _,plan,state=batch.load(folder);by={j['id']:j for j in plan['jobs']};memo={}
        missing=[j['id'] for j in plan['jobs'] if batch.job_status(folder,j,state,by,memo)!='candidate']
        if not missing:return True
        failed=[key for key,value in state['jobs'].items() if key in by and value.get('state')=='failed']
        limited=[key for key,value in state['jobs'].items() if key in by and value.get('state')=='rate_limited']
        if failed:
            batch.atomic_json(status_path,{'phase':'generation_needs_inspection','failed':failed,'game_installed':False});return False
        if limited:
            if waits>=max_waits:
                batch.atomic_json(status_path,{'phase':'quota_wait_limit_reached','rate_limited':limited,'waits':waits,'game_installed':False});return False
            # 한도 해제 시각을 단정하지 않는다. 한 시간 뒤 재개를 시도하고, 재차 한도면 다시 기다린다.
            resume_at=time.time()+3600;waits+=1
            batch.atomic_json(status_path,{'phase':'waiting_for_quota','rate_limited':limited,'waits':waits,
                'next_attempt_utc':datetime.fromtimestamp(resume_at,timezone.utc).isoformat(),'game_installed':False})
            print(f'ChatGPT 한도 대기 {waits}회. 한 시간 뒤 같은 배치를 재개 시도한다.',flush=True)
            while time.time()<resume_at:time.sleep(min(30,max(0,resume_at-time.time())))
        batch.atomic_json(status_path,{'phase':phase,'quota_waits':waits,'game_installed':False})
        before=sum(v.get('state')=='candidate' for v in state['jobs'].values())
        try:code=batch.run(folder,scope='all',limit=0)
        except Exception as exc:
            batch.atomic_json(status_path,{'phase':'generation_needs_inspection','error':str(exc),'game_installed':False});raise
        if code==0:
            _,_,after=batch.load(folder)
            if sum(v.get('state')=='candidate' for v in after['jobs'].values())<=before:
                batch.atomic_json(status_path,{'phase':'generation_needs_inspection','error':'미해결 참조로 생성이 진행되지 않음','game_installed':False});return False
        if code not in (0,9):
            batch.atomic_json(status_path,{'phase':'generation_needs_inspection','exit_code':code,'game_installed':False});return False


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out',type=Path,default=batch.DEFAULT_OUT)
    parser.add_argument('--wait-pid',type=int)
    parser.add_argument('--quota-waits',type=int,default=48)
    args=parser.parse_args()
    if args.quota_waits<0:raise SystemExit('한도 대기 횟수는 0 이상이어야 함')
    folder=args.out.resolve();status_path=folder/'pipeline.json'
    guard=(folder/'full_pipeline.lock').open('a')
    try:fcntl.flock(guard,fcntl.LOCK_EX|fcntl.LOCK_NB)
    except BlockingIOError:raise SystemExit('전체 파이프라인이 이미 실행 중임')
    if args.wait_pid:
        identity=process_identity(args.wait_pid)
        if not identity or 'layer_batch.py run --scope all' not in identity:
            raise SystemExit('현재 전체 생성 프로세스의 정확한 식별이 필요함')
        batch.atomic_json(status_path,{'phase':'generating_initial','pid':args.wait_pid,'process_identity':identity,'game_installed':False})
        while process_identity(args.wait_pid)==identity:time.sleep(30)
    else:
        reconcile(folder)
        batch.atomic_json(status_path,{'phase':'generating_initial','pid':os.getpid(),'process_identity':process_identity(os.getpid()),'game_installed':False})
    if not ensure_generation(folder,status_path,'generating_initial',args.quota_waits):return
    batch.atomic_json(status_path,{'phase':'reconciling_run_order','game_installed':False})
    reconcile(folder)
    if not ensure_generation(folder,status_path,'generating_corrected_run',args.quota_waits):return
    batch.atomic_json(status_path,{'phase':'preparing_full_review','game_installed':False})
    batch.review(folder);batch.motion_review(folder)
    batch.atomic_json(status_path,{'phase':'generated_waiting_manual_qa','game_installed':False,
        'note':'전체 생성 후보와 검토 자료 준비. 관절·비율·손 접촉·가림 검사와 사용자 선택·게임 검증은 별도다.'})
    print('전체 생성·검토 자료 준비. 수동 원화 검수와 사용자 선택 전이며 게임에는 적용하지 않았다.',flush=True)


if __name__=='__main__':main()
