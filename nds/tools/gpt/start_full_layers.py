#!/usr/bin/env python3
"""전체 생성·검토·측정을 대화 세션과 분리된 사용자 운영체제 작업으로 시작한다."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import plistlib
import subprocess
import sys

from layer_batch import DEFAULT_OUT,ROOT,atomic_json


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out',type=Path,default=DEFAULT_OUT)
    parser.add_argument('--geometry-python',type=Path)
    parser.add_argument('--detached-full',action='store_true')
    args=parser.parse_args();folder=args.out.resolve()
    services=folder/'services';services.mkdir(parents=True,exist_ok=True)
    logs=folder/'run_logs';logs.mkdir(exist_ok=True)
    suffix=hashlib.sha256(str(folder).encode()).hexdigest()[:10]
    domain=f'gui/{os.getuid()}';here=Path(__file__).resolve().parent
    specs=[('full',Path(sys.executable),here/'finish_full_layers.py',[]),
           ('review',Path(sys.executable),here/'watch_layer_review.py',['--watch'])]
    if args.geometry_python:
        if not args.geometry_python.is_file():raise SystemExit('관절 측정용 파이썬 경로가 없음')
        specs.append(('geometry',args.geometry_python.absolute(),here/'watch_layer_geometry.py',['--watch']))
    manifest_path=folder/'service_manifest.json'
    previous=json.loads(manifest_path.read_text()) if manifest_path.exists() else {}
    results=[]
    for kind,python,script,extra in specs:
        label=f'com.spike.volleyball.layers.{suffix}.{kind}'
        arguments=['/usr/bin/caffeinate','-i',str(python),'-u',str(script),'--out',str(folder),*extra]
        plist={'Label':label,'ProgramArguments':arguments,'WorkingDirectory':str(ROOT.parent),
            'RunAtLoad':True,'KeepAlive':False,'ProcessType':'Background',
            'StandardOutPath':str(logs/f'persistent_{kind}.log'),'StandardErrorPath':str(logs/f'persistent_{kind}.err')}
        if kind=='geometry':plist['EnvironmentVariables']={'HF_HUB_OFFLINE':'1'}
        if kind=='full' and args.detached_full:
            old=next((item for item in previous.get('services',[]) if item.get('kind')=='full' and item.get('backend')=='detached'),None)
            if old:
                check=subprocess.run(['ps','-p',str(old['pid']),'-o','command='],capture_output=True,text=True)
                if check.returncode==0 and str(script) in check.stdout and str(folder) in check.stdout:
                    results.append(old);print(f'이미 실행 중인 독립 프로세스: {old["pid"]}',flush=True);continue
            existing=subprocess.run(['launchctl','print',domain+'/'+label],capture_output=True,text=True)
            if existing.returncode==0:
                if any(line.strip()=='state = running' for line in existing.stdout.splitlines()):
                    raise SystemExit('기존 전체 작업이 실행 중이라 중복 시작하지 않음')
                subprocess.run(['launchctl','bootout',domain+'/'+label],check=True,capture_output=True)
            stdout=logs/'persistent_full_detached.log';stderr=logs/'persistent_full_detached.err'
            with stdout.open('ab',buffering=0) as out,stderr.open('ab',buffering=0) as err:
                child=subprocess.Popen(arguments,stdin=subprocess.DEVNULL,stdout=out,stderr=err,
                    cwd=ROOT.parent,start_new_session=True,close_fds=True)
            results.append({'kind':kind,'backend':'detached','pid':child.pid,'command':arguments,'stdout':str(stdout),'stderr':str(stderr)})
            print(f'독립 프로세스 시작: {kind}, 번호 {child.pid}',flush=True)
            continue
        path=services/f'{kind}.plist';path.write_bytes(plistlib.dumps(plist))
        existing=subprocess.run(['launchctl','print',domain+'/'+label],capture_output=True,text=True)
        running=existing.returncode==0 and any(line.strip()=='state = running' for line in existing.stdout.splitlines())
        if running:
            print(f'이미 실행 중인 운영체제 작업: {kind}',flush=True)
        else:
            if existing.returncode==0:
                subprocess.run(['launchctl','bootout',domain+'/'+label],check=True,capture_output=True)
            subprocess.run(['launchctl','bootstrap',domain,str(path)],check=True,capture_output=True)
            print(f'운영체제 독립 작업 등록: {kind}',flush=True)
        results.append({'kind':kind,'label':label,'plist':str(path),'stdout':plist['StandardOutPath'],'stderr':plist['StandardErrorPath']})
    atomic_json(folder/'service_manifest.json',{'note':'명시적으로 시작한 전체 작업. 대화 실행 세션 종료와 분리되며 로그인 시 자동 재등록하지 않는다. 게임 적용 없음.','domain':domain,'services':results})


if __name__=='__main__':main()
