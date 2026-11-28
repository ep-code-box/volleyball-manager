#!/usr/bin/env python3
"""진행 중 결과를 보존한 뒤 필수 생성만 이어 간다. 추가 보강·마스크 자동 요청 없음."""
import argparse
import json
import subprocess
import time
from pathlib import Path
import layer_batch as batch
from core_policy import core_jobs


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--wait-pid',type=int,required=True);args=p.parse_args()
    folder=batch.DEFAULT_OUT
    while True:
        proc=subprocess.run(['ps','-p',str(args.wait_pid),'-o','command='],capture_output=True,text=True)
        if proc.returncode or 'finish_full_layers.py' not in proc.stdout:break
        time.sleep(5)
    _,plan,state=batch.load(folder)
    for key,value in list(state['jobs'].items()):
        if value.get('state')=='failed' and '종료값 75' in value.get('error',''):
            batch.retry(folder,key,False)
    required=core_jobs(plan)
    batch.atomic_json(folder/'pipeline.json',{'phase':'generating_core','required_count':len(required),'game_installed':False})
    code=batch.run(folder,only=required,limit=0)
    while code==9:
        batch.atomic_json(folder/'pipeline.json',{'phase':'waiting_for_quota','required_count':len(required),'game_installed':False})
        for _ in range(120):time.sleep(30)
        code=batch.run(folder,only=required,limit=0)
    batch.atomic_json(folder/'pipeline.json',{'phase':'core_generated_waiting_review' if code==0 else 'waiting_for_quota' if code==9 else 'generation_needs_inspection','required_count':len(required),'game_installed':False})
    if code==0:batch.review(folder)


if __name__=='__main__':main()
