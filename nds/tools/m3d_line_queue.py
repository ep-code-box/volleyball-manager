"""승인한 선 굵기로 게임에 쓰는 프레임만 다시 뽑고 변환·빌드까지 잇는다.

준비: python3 nds/tools/m3d_line_queue.py prepare 기존렌더폴더 새폴더
실행: python3 nds/tools/m3d_line_queue.py run 새폴더
중단·실패 후 같은 실행 명령을 쓰면 완료된 작업은 검증하고 건너뛴다.
"""
import concurrent.futures
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import threading
import time
from PIL import Image
import mk3d

ROOT = Path(__file__).resolve().parents[2]
HAIRS = ['bob', 'short', 'bun', 'long', 'braid']
BLENDER = '/Applications/Blender.app/Contents/MacOS/Blender'


def write_json(path, value):
    tmp = path.with_suffix(path.suffix + '.tmp')
    tmp.write_text(json.dumps(value, ensure_ascii=False, indent=2))
    tmp.replace(path)


def prepare(source, out):
    if (out/'plan.json').exists():
        raise RuntimeError('이미 준비된 폴더입니다. 실행 명령으로 이어가세요.')
    out.mkdir(parents=True, exist_ok=True)
    shutil.copytree(ROOT/'nds/tools/blender/poses', out/'poses', dirs_exist_ok=True)
    shutil.copy2(source/'q31.glb', out/'q31.glb')
    tasks = []
    specs = list(mk3d.CLIPS.items())
    priority = ['k_walk', 'f_spike', 'r_block', 'f_dig']
    specs.sort(key=lambda x: priority.index(x[1][0]) if x[1][0] in priority else 4)
    for h in HAIRS:
        base = source/f'hs_{h}'; target = out/f'hs_{h}'
        for name, spec in specs:
            pic, pos = spec[:2]
            directory = target/pic; directory.mkdir(parents=True, exist_ok=True)
            names = [p.name for p in sorted((base/pic).glob('f*.png'))]
            write_json(directory/'frame_sources.json', names)
            md = (pos if pos.startswith('..') else 'dry_'+pos).replace('../', '')
            (target/md).mkdir(parents=True, exist_ok=True)
            shutil.copy2(base/md/'meta.json', target/md/'source_meta.json')
            original = mk3d.clip_rows(base, name, spec)
            planned = mk3d.clip_rows(target, name, spec, allow_missing=True)
            assert [(g,f.name,m) for g,f,m in original] == [(g,f.name,m) for g,f,m in planned]
            selected = [f.name for _,f,_ in original]
            own_meta = json.loads((base/pic/'meta.json').read_text())
            own = dict(zip(names, own_meta))
            job = json.loads((base/f'jk_{pic}.json').read_text())
            job.update(vrm=str(out/'q31.glb'), out=str(directory), line=0.0032, freestyle=3.0,
                       poses=str(out/'poses'/Path(job['poses']).name), resume=True,
                       preview_frames=[Path(f).stem[1:] for f in selected])
            key = f'{h}__{pic}'
            write_json(out/(key+'.json'), job)
            write_json(directory/'expected_meta.json', [own[f] for f in selected])
            tasks.append(dict(key=key, directory=str(directory), selected=selected))
    (out/'done').mkdir(exist_ok=True); (out/'logs').mkdir(exist_ok=True)
    write_json(out/'plan.json', tasks)
    print(f'준비 완료: {len(tasks)}묶음, 그림 {sum(len(t["selected"]) for t in tasks)}장', flush=True)


def validate(task):
    directory = Path(task['directory'])
    actual = sorted(p.name for p in directory.glob('f*.png'))
    assert actual == task['selected'], f'{task["key"]}: 그림 번호 불일치'
    meta = json.loads((directory/'meta.json').read_text())
    expected = json.loads((directory/'expected_meta.json').read_text())
    assert len(meta) == len(expected), f'{task["key"]}: 메타정보 수 불일치'
    for a,b in zip(meta,expected):
        assert abs(a[0]-b[0])<0.00001, f'{task["key"]}: 동작 시각 불일치'
        for name in a[4]:
            assert max(abs(x-y) for x,y in zip(a[4][name],b[4][name])) <= 0.11, f'{task["key"]}: {name} 위치 변화'
    for name in actual:
        with Image.open(directory/name) as image:
            image.verify()


def run(out):
    lock = out/'pid'
    if lock.exists():
        try: os.kill(int(lock.read_text()), 0)
        except ProcessLookupError: pass
        else: raise RuntimeError('이미 실행 중인 작업입니다.')
    lock.write_text(str(os.getpid()))
    tasks = json.loads((out/'plan.json').read_text())
    stop = threading.Event()
    def worker(task):
        if stop.is_set(): return
        key = task['key']; receipt = out/'done'/(key+'.json')
        try:
            if receipt.exists():
                validate(task); return
            for attempt in range(2):
                for name in task['selected']:
                    frame = Path(task['directory'])/name
                    if frame.exists():
                        try:
                            with Image.open(frame) as image: image.verify()
                        except (OSError, SyntaxError): frame.unlink()
                print(time.strftime('%H:%M:%S'), '시작', key, '시도', attempt+1, flush=True)
                log = out/'logs'/(key+'.log')
                with log.open('a') as stream:
                    process = subprocess.Popen([BLENDER,'-b','--factory-startup','-t','1','-P',
                        str(ROOT/'nds/tools/blender/toon.py'),'--',str(out/(key+'.json'))],
                        cwd=ROOT,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,errors='replace')
                    timer = threading.Timer(1200, process.kill); timer.start()
                    try:
                        for line in process.stdout:
                            if 'degenerated triangle detected' not in line and 'appears twice, correcting' not in line:
                                stream.write(line); stream.flush()
                        code = process.wait()
                    finally: timer.cancel()
                if code == 0:
                    validate(task)
                    write_json(receipt,dict(frames=len(task['selected']),completed=time.time()))
                    print(time.strftime('%H:%M:%S'), '완료', key, len(task['selected']), flush=True)
                    return
            raise RuntimeError(f'{key}: 두 번 실행해도 끝나지 않았습니다.')
        except Exception:
            stop.set()
            raise
    try:
        write_json(out/'state.json',dict(stage='그림 생성 중',total_frames=sum(len(t['selected']) for t in tasks)))
        with concurrent.futures.ThreadPoolExecutor(max_workers=2) as executor:
            for result in executor.map(worker,tasks): pass
        if stop.is_set(): raise RuntimeError('그림 생성 중 오류가 발생했습니다.')
        backup=out/'before_convert'; backup.mkdir(exist_ok=True)
        for rel in ['nds/source/m3d_data.c','nds/source/m3d_data.h','nds/nitrofs_3d/m3d_lz.bin']:
            if not (backup/Path(rel).name).exists(): shutil.copy2(ROOT/rel,backup/Path(rel).name)
        steps = [
            ('변환',[sys.executable,str(ROOT/'nds/tools/mk3d.py'),','.join(str(out/f'hs_{h}') for h in HAIRS),str(out/'접촉장면.png')]),
            ('최종 데이터 검수',[sys.executable,str(ROOT/'nds/tools/m3d_review.py'),str(out/'review')]),
            ('DS 기본판 빌드',['make','-C','nds']),
            ('DS 그림판 빌드',['make','-C','nds','M3D=1']),
            ('PC 빌드',['make','-C','native']),
            ('접촉·바운드 검사',['make','-C','native','contact','after-ball-check','M3D=1'])]
        for name,command in steps:
            write_json(out/'state.json',dict(stage=name))
            with (out/'logs'/(name+'.log')).open('w') as log:
                subprocess.run(command,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
        write_json(out/'state.json',dict(stage='확대 시트·에뮬레이터 검수 대기',completed=time.time()))
        print('생성·변환·빌드·수치 검사 완료. 화면 검수가 남았습니다.',flush=True)
    except Exception as error:
        write_json(out/'state.json',dict(stage='오류로 중단',error=str(error)))
        raise
    finally:
        lock.unlink(missing_ok=True)


if __name__ == '__main__':
    if sys.argv[1] == 'prepare': prepare(Path(sys.argv[2]).resolve(),Path(sys.argv[3]).resolve())
    elif sys.argv[1] == 'run': run(Path(sys.argv[2]).resolve())
    else: raise SystemExit('prepare 또는 run 명령이 필요합니다.')
