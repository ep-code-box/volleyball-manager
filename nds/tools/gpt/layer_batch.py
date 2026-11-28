#!/usr/bin/env python3
"""사파리 ChatGPT용 공통 몸체·부착 머리카락 후보 생성 배치. 게임 입력에는 쓰지 않는다."""
from __future__ import annotations

import argparse
from collections import Counter
from contextlib import contextmanager
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from datetime import datetime, timezone

from PIL import Image, ImageDraw, ImageFont

argparse._ = lambda s: {'usage: ': '사용법: ', 'positional arguments': '명령',
                        'optional arguments': '선택 인자', 'options': '선택 인자',
                        'show this help message and exit': '도움말을 표시하고 종료'}.get(s, s)

ROOT = Path(__file__).resolve().parents[2]
DRIVER = Path(__file__).with_name('gpt_edit.py')
DEFAULT_OUT = ROOT/'art/incoming/attachment_layers_20261128'
VIEWS = {'side_level': '오른쪽 옆모습, 고개 수평',
         'side_up': '오른쪽 옆모습, 고개 30도 위',
         'side_down': '오른쪽 옆모습, 고개 30도 아래',
         'front_level': '정면, 고개 수평', 'back_level': '뒷모습, 고개 수평',
         'quarter_front': '오른쪽을 향한 정면 쪽 45도 사선',
         'quarter_back': '오른쪽을 향한 뒤쪽 45도 사선'}
HAIRS = ['귀 아래 단정한 단발', '뒤통수에 묶은 짧은 포니테일',
         '정수리 뒤 둥근 똥머리, 늘어진 꼬리 없음', '등 가운데까지 내려오는 긴 포니테일']
CHEER = ['무릎을 살짝 굽힌 편한 대기, 양손은 가슴 앞', '다리를 펴며 양팔을 어깨 높이로 올리기',
         '도약 직전 양팔을 머리 위로 펴기', '두 팔 만세로 뛰어오르기',
         '만세한 채 내려와 무릎을 굽혀 착지', '팔을 내리며 편한 대기로 복귀']
HIFIVE = ['동료를 향해 편하게 서서 한 손을 어깨 옆으로 들기', '손바닥을 펴고 동료 쪽으로 팔꿈치를 펴기',
          '한 손바닥이 머리 높이에서 가상의 동료 손에 닿기 직전',
          '같은 높이에서 손바닥을 맞댄 순간, 손가락은 자연스럽게 펴기',
          '손을 떼고 팔꿈치를 부드럽게 굽히기', '팔을 내리고 편한 대기로 복귀']
COMMON = ('첫 첨부 style_ok_sheet.png의 선화·셀 명암·색감이 절대 기준이다. 같은 성인 여자배구 선수, '
          '같은 얼굴과 두개골 크기, 몸통·허벅지·종아리 뼈 길이, 건강하고 탄탄한 8등신 체형을 유지한다. '
          '빨강·검정 민소매 유니폼, 몸에 붙는 짧은 검정 스판 하의, 검정 무릎 보호대, 흰 운동화. '
          '실존 인물·팀·로고·등번호·글자·공·효과·바닥 그림자는 없다. '
          '화면에 지정한 부품 한 개 또는 인물 한 명만 그린다. 다른 칸의 조각이나 추가 팔다리는 없다. ')
BODY_RULE = ('공통 몸체와 얼굴만 있는 전신 한 명을 그린다. 머리카락·앞머리·묶음·머리 장식은 전혀 없는 '
             '매끈한 두피다. 얼굴·눈·코·입·귀는 남긴다. 대머리용 모자나 피부색 머리카락을 그리지 않는다. '
             '주 기준은 두 번째 첨부의 공통 선수다. 뒤의 기존 자세 그림은 동작만 참고하며 체형·머리 크기를 복사하지 않는다. '
             '1024×1024 전체 캔버스, 오른쪽을 보는 옆모습, 전신과 사방 64픽셀 이상 여백, 투명 배경. '
             '머리·손발이 캔버스에 닿지 않는다. 인물 경계 상자 높이를 맞추지 말고 굽힌 자세에도 같은 뼈 길이를 쓴다. '
             '네트 앞 동작은 몸을 곧게 세우며 팔을 네트 아래·앞으로 휘두르지 않는다. ')


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def atomic_json(path, value):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_suffix(path.suffix+'.tmp')
    temporary.write_text(json.dumps(value, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
    temporary.replace(path)


def target(folder, relative):
    path = (Path(folder)/relative).resolve()
    if not path.is_relative_to(Path(folder).resolve()):
        raise ValueError('출력 경로가 배치 폴더 밖에 있음')
    return path


def prepare(folder, views, reference):
    folder = Path(folder).resolve()
    folder.mkdir(parents=True, exist_ok=True)
    if (folder/'plan.json').exists():
        raise ValueError('계획이 이미 있음. 기존 계획은 status/run으로 이어서 사용하거나 새 폴더를 지정한다.')
    protected = [ROOT/'source']+[ROOT/f'art/gpt_h{i}' for i in range(4)]
    if any(folder.is_relative_to(p) for p in protected):
        raise ValueError('게임 입력 폴더는 후보 출력 위치로 사용할 수 없음')
    names = re.findall(r'^\s+FR_(\w+),', (ROOT/'source/sprite_data.h').read_text(), re.M)
    style = ROOT/'art/ref/style_ok_sheet.png'
    reference = Path(reference).resolve()
    for p in [style, reference]+[ROOT/f'art/gpt_h{i}/IDLE0.png' for i in range(4)]:
        if not p.is_file():
            raise ValueError(f'참조 그림 없음: {p}')
    jobs = []

    def add(key, kind, prompt, dependencies=(), references=(), pose=None):
        jobs.append(dict(id=key, kind=kind, dependencies=list(dependencies),
                         references=[str(p) for p in references], output=f'candidates/{key}.png',
                         prompt='prompts/'+key+'.txt', pose=pose, requested_size=[1024, 1024]))
        dest = target(folder, jobs[-1]['prompt'])
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text(COMMON+prompt, encoding='utf-8')

    add('reference/body', 'reference', BODY_RULE+
        '둘째 첨부의 기준 대기 자세를 유지하고 머리카락만 제거한다. 가려졌던 두피·귀·목·어깨를 자연스럽게 복구한다.',
        references=[style, reference])
    for view in views:
        add('reference/head_'+view, 'reference',
            '둘째 첨부와 같은 공통 선수의 머리·얼굴·목만 그린다. 머리카락이 전혀 없는 두피다. '+VIEWS[view]+'. '
            '1024×1024 투명 캔버스. 정수리에서 턱까지 길이 400픽셀, 귀 높이의 두개골 중심은 (512,512), '
            '목 아래 기준점은 (512,800)에 배치한다. 모든 머리 각도에서 같은 두개골 크기다. 전신은 그리지 않는다.',
            dependencies=['reference/body'], references=[style])
    for style_id, description in enumerate(HAIRS):
        for view in views:
            head = 'reference/head_'+view
            for layer, sways in [('front', ['rest']), ('back', ['rest', 'left', 'right'])]:
                for sway in sways:
                    layer_text = ('앞머리와 얼굴 앞쪽에 놓이는 옆머리만' if layer == 'front' else
                                  '두개골 뒤를 덮는 머리와 뒤쪽 묶음만. 앞머리·얼굴 앞 옆머리는 제외')
                    motion = {'rest': '자연스럽게 멈춘 상태', 'left': '달릴 때 묶음 끝이 화면 왼쪽으로 휘날리는 상태',
                              'right': '반동으로 묶음 끝이 화면 오른쪽으로 움직이는 상태'}[sway]
                    add(f'hair/h{style_id}/{view}/{layer}_{sway}', 'hair',
                        f'둘째 첨부는 부착 기준 두피·얼굴이며 셋째 첨부는 머리 모양 견본이다. {description}. '
                        f'{VIEWS[view]}. {motion}. {layer_text} 분리된 부품 하나로 그린다. '
                        '얼굴·피부·귀·목·몸·옷·가이드·마네킹은 결과에 전혀 남기지 않는다. '
                        '1024×1024 투명 캔버스를 기준 머리와 그대로 공유한다. 기준 머리를 확대·이동하거나 부품을 칸 중앙으로 재정렬하지 않는다. '
                        '빈 공간도 그대로 유지하고 머리 부품의 원래 부착 위치를 보존한다. 두개골 크기는 같고 묶음 끝만 움직인다.',
                        dependencies=[head], references=[style, ROOT/f'art/gpt_h{style_id}/IDLE0.png'])
    # 새 만세·하이파이브를 먼저 검토할 수 있게 우선 배치한다.
    pose_jobs = [(f'CHEER_NEW{i}', text, 'cheer') for i, text in enumerate(CHEER)]
    pose_jobs += [(f'HIFIVE{i}', text, 'hifive') for i, text in enumerate(HIFIVE)]
    pose_jobs += [(name, f'마지막 첨부의 {name} 자세와 팔다리 동작을 유지한다.', 'body') for name in names]
    previous = {}
    for name, text, kind in pose_jobs:
        refs, deps = [style], ['reference/body']
        if kind == 'body':
            refs.append(ROOT/f'art/gpt_h1/{name}.png')
        elif kind in previous:
            deps.append(previous[kind])
            text += ' 마지막 첨부는 직전 동작이다. 같은 인물 크기와 이동 궤적을 유지해 그 다음 순간을 그린다.'
        key = 'body/'+name
        add(key, kind, BODY_RULE+text+
            (' 동료는 그리지 않고 상대 손이 닿을 지점만 생각해 한 명만 그린다.' if kind == 'hifive' else ''),
            dependencies=deps, references=refs, pose=name)
        previous[kind] = key
        add('occlusion/'+name, 'occlusion',
            '둘째 첨부의 몸체와 픽셀 배치를 바꾸지 말고 흑백 가림 마스크만 그린다. '
            '게임에서 머리카락보다 앞에 보여야 할 팔·손·장비 영역만 흰색(255), 나머지 전부 검정(0)이다. '
            '흑백 1024×1024 불투명 마스크, 회색·선·글자 없음. 해당 영역이 없으면 전부 검정이다. '
            '팔·손 그림을 새로 그리는 작업이 아니다. 결과 마스크로 원래 몸체 픽셀을 다시 덮어쓸 예정이다. '
            '캔버스 크기·좌표는 원본과 정확히 같게 유지한다.',
            dependencies=[key], references=[style], pose=name)
    # 첨부 순서: 화풍 → 핵심 의존 그림 → 견본/기존 자세 → 직전 동작.
    for job in jobs:
        deps = job['dependencies']
        by_id = {j['id']: j for j in jobs}
        refs = job['references']
        job['inputs'] = [{'file': refs[0]}]
        if deps:
            job['inputs'].append({'job': deps[0]})
        job['inputs'] += [{'file': p} for p in refs[1:]]
        job['inputs'] += [{'job': dep} for dep in deps[1:]]
        assert all(dep in by_id for dep in deps)
    plan = dict(version=1, note='생성 후보 전용. 게임 적용·자동 승인·롬 빌드 없음.',
                views=views, jobs=jobs, style_sha256=digest(style),
                reference=str(reference), reference_sha256=digest(reference))
    atomic_json(folder/'plan.json', plan)
    hooks = {'note': '생성 후 실제 그림에서 측정할 값. null은 미측정이며 게임에 쓸 수 없다. 좌표는 원본 이미지 픽셀이다.',
             'draw_order': ['hair_back', 'body', 'hair_front', 'body_occluder'],
             'poses': {name: {'body': f'candidates/body/{name}.png',
                             'occlusion_mask': f'candidates/occlusion/{name}.png',
                             'head_view': None, 'head_pivot': None, 'head_angle_deg': None,
                             'head_scale': None, 'root_pivot': None, 'hand_contacts': None,
                             'occlusion_reviewed': False} for name, _, _ in pose_jobs},
             'hair_parts': {j['id']: {'image': j['output'], 'attachment_pivot': None,
                                      'reference_head_length': None} for j in jobs if j['kind'] == 'hair'}}
    atomic_json(folder/'attachment_hooks.json', hooks)
    atomic_json(folder/'motion_sequences.json', {
        'note': '제작·검토용 순서. 엔진 프레임 등록·시간 조정은 아직 하지 않았다.',
        'cheer_new': [f'CHEER_NEW{i}' for i in range(6)],
        'hifive': [f'HIFIVE{i}' for i in range(6)],
        'walk': [f'WALK{i}' for i in range(8)],
        'carry': [f'CARRY{i}' for i in range(8)],
        'run': [f'RUN{i}' for i in range(6)],
        'dig': ['DIG0', 'DIG_MID1', 'DIG_MID2', 'DIG1', 'DIG_FOLLOW', 'DIG_RECOVER'],
        'set': ['SET0', 'SET_RAISE', 'SET_CATCH', 'SET1', 'SET_FOLLOW', 'SET_RECOVER'],
        'dive': ['DIVE0', 'DIVE_PUSH', 'DIVE_FLIGHT', 'DIVE1', 'DIVE_LAND', 'DIVE2'],
        'block': ['BLOCKREADY', 'BLOCK_CROUCH', 'BLOCK0', 'BLOCK1', 'BLOCK_FALL', 'BLOCK_LAND'],
        'spike': ['APPR0', 'APPR1', 'JUMPUP', 'BACKSWING', 'SPIKE_ELBOW', 'SPIKE_ACCEL', 'HIT', 'FOLLOW', 'SPIKE_LAND']})
    atomic_json(folder/'state.json', {'jobs': {}})
    print(f'후보 생성 계획 {len(jobs)}건 준비: {folder}')
    print('자동 생성·게임 적용 없음. run으로 원하는 범위만 실행한다.')
    return plan


def load(folder):
    folder = Path(folder).resolve()
    plan = json.loads((folder/'plan.json').read_text())
    state = json.loads((folder/'state.json').read_text())
    ids = [j['id'] for j in plan['jobs']]
    if len(ids) != len(set(ids)):
        raise ValueError('중복 작업 이름')
    seen = set()
    for j in plan['jobs']:
        if not set(j['dependencies']) <= seen:
            raise ValueError('의존 작업 순서 오류')
        seen.add(j['id'])
        target(folder, j['output'])
        target(folder, j['prompt'])
    return folder, plan, state


def input_paths(folder, job, by_id):
    return [Path(i['file']) if 'file' in i else target(folder, by_id[i['job']]['output']) for i in job['inputs']]


def fingerprint(folder, job, by_id):
    paths = input_paths(folder, job, by_id)
    if any(not p.is_file() for p in paths):
        return None
    data = {'job': job, 'prompt': target(folder, job['prompt']).read_text(),
            'inputs': [digest(p) for p in paths]}
    return hashlib.sha256(json.dumps(data, sort_keys=True, ensure_ascii=False).encode()).hexdigest()


def job_status(folder, job, state, by_id, memo=None):
    memo = {} if memo is None else memo
    if job['id'] in memo:
        return memo[job['id']]
    if any(job_status(folder, by_id[dep], state, by_id, memo) != 'candidate' for dep in job['dependencies']):
        result = 'waiting'
    else:
        path = target(folder, job['output'])
        receipt = state['jobs'].get(job['id'], {})
        if not path.exists():
            result = 'pending' if fingerprint(folder, job, by_id) else 'missing_reference'
        elif not receipt.get('output_sha256'):
            result = 'untracked'
        elif digest(path) != receipt['output_sha256'] or fingerprint(folder, job, by_id) != receipt.get('input_sha256'):
            result = 'stale'
        else:
            result = 'candidate'
    memo[job['id']] = result
    return result


def selected_jobs(plan, scope, only):
    by_id = {j['id']: j for j in plan['jobs']}
    if only and any(key not in by_id for key in only):
        raise ValueError('지정한 작업 이름이 계획에 없음')
    chosen = set(only or [j['id'] for j in plan['jobs'] if scope == 'all' or
                          (scope == 'hair' and j['kind'] == 'hair') or
                          (scope == 'reference' and j['kind'] == 'reference') or
                          (scope == 'celebration' and (j['kind'] in ('cheer', 'hifive') or
                           j['pose'] in ('CHEER0', 'CHEER1', 'CHEER2'))) or
                          (scope == 'body' and j['kind'] in ('body', 'cheer', 'hifive', 'occlusion'))])
    if scope == 'celebration' and not only:
        poses = {by_id[k]['pose'] for k in chosen}
        chosen.update(j['id'] for j in plan['jobs'] if j['kind'] == 'occlusion' and j['pose'] in poses)
    def include(key):
        for dep in by_id[key]['dependencies']:
            if dep not in chosen:
                chosen.add(dep)
                include(dep)
    for key in list(chosen):
        include(key)
    return [j for j in plan['jobs'] if j['id'] in chosen]


@contextmanager
def safari_lock(path=None):
    path = path or Path(tempfile.gettempdir())/'volleyball_safari_layer_batch.lock'
    with Path(path).open('a') as handle:
        try:
            fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            raise ValueError('다른 머리 부착 배치가 사파리를 사용 중이다.')
        try:
            yield
        finally:
            fcntl.flock(handle, fcntl.LOCK_UN)


def safari_generate(inputs, prompt, destination, log_path):
    # 기존 운송 도구는 투명 입력을 RGB로 바꾼다. 참조만 흰 배경으로 합쳐
    # 투명 부분이 검게 붙는 것을 방지하며 생성 원본은 손대지 않는다.
    with tempfile.TemporaryDirectory(prefix='spike-layer-refs-') as temporary:
        flattened = []
        for i, path in enumerate(inputs):
            with Image.open(path) as original:
                rgba = original.convert('RGBA')
                bg = Image.new('RGBA', rgba.size, 'white')
                bg.alpha_composite(rgba)
                output = Path(temporary)/f'{i}_{path.stem.replace(",", "_")}.png'
                bg.convert('RGB').save(output)
                flattened.append(output)
        env = dict(os.environ, NEWCHAT='1')
        with log_path.open('w', encoding='utf-8') as log:
            process = subprocess.run([sys.executable, str(DRIVER), ','.join(map(str, flattened)), prompt, str(destination)],
                                     env=env, stdout=log, stderr=subprocess.STDOUT, timeout=900)
        try:
            result = subprocess.run(['osascript', '-e', 'tell application "Safari" to get URL of current tab of front window'],
                                    capture_output=True, text=True, timeout=10)
            url = result.stdout.strip()
        except (OSError, subprocess.TimeoutExpired):
            url = ''
        atomic_json(log_path.with_name('provenance.json'),
                    {'conversation_url': url if url.startswith('https://chatgpt.com/') else None,
                     'driver': str(DRIVER), 'driver_sha256': digest(DRIVER)})
        return process.returncode


def image_info(path):
    with Image.open(path) as im:
        im.verify()
    with Image.open(path) as im:
        extrema = im.convert('RGBA').getchannel('A').getextrema()
        return {'size': list(im.size), 'transparent_pixels': extrema[0] < 255,
                'visible_pixels': extrema[1] > 0, 'color_count': len(im.getcolors(2) or [0, 0, 0])}


def run(folder, scope='all', only=None, limit=1, generate=safari_generate):
    folder, plan, state = load(folder)
    by_id = {j['id']: j for j in plan['jobs']}
    completed = 0
    with safari_lock():
        for job in selected_jobs(plan, scope, only):
            status = job_status(folder, job, state, by_id)
            if status == 'candidate':
                continue
            if status != 'pending':
                raise ValueError(f'{job["id"]}: {status}. 참조·이력을 확인하거나 retry로 별도 보관 후 재시도한다.')
            if limit and completed >= limit:
                break
            destination = target(folder, job['output'])
            destination.parent.mkdir(parents=True, exist_ok=True)
            stamp = datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%S%fZ')
            attempt = folder/'attempts'/stamp
            attempt.mkdir(parents=True)
            temporary = attempt/'candidate.png'
            log = attempt/'generation.log'
            signature = fingerprint(folder, job, by_id)
            prompt = target(folder, job['prompt']).read_text()
            print(f'생성 중: {job["id"]}', flush=True)
            try:
                code = generate(input_paths(folder, job, by_id), prompt, temporary, log)
                log_text = log.read_text(errors='replace') if log.exists() else ''
                if code == 9 or 'ERR 이미지 생성 한도' in log_text:
                    state['jobs'][job['id']] = {'state': 'rate_limited', 'log': str(log.relative_to(folder))}
                    atomic_json(folder/'state.json', state)
                    print('ChatGPT 한도에 걸려 큐를 멈췄다. 한도가 풀린 뒤 같은 run 명령으로 이어서 실행한다.')
                    return 9
                if code or not temporary.exists():
                    raise ValueError(f'생성 실패: 종료값 {code}, 기록 {log}')
                info = image_info(temporary)
                if min(info['size']) < 64 or not info['visible_pixels']:
                    raise ValueError('비어 있거나 너무 작은 결과 그림')
                if job['kind'] != 'occlusion' and info['color_count'] < 2:
                    raise ValueError('그림 없이 단색만 있는 결과')
                if signature != fingerprint(folder, job, by_id):
                    raise ValueError('생성 중 참조나 요청문이 바뀌어 결과를 후보로 채택하지 않음')
                if destination.exists():
                    raise ValueError('생성 중 출력이 생겨 덮어쓰지 않음')
                temporary.replace(destination)
                state['jobs'][job['id']] = dict(state='candidate', input_sha256=signature,
                    output_sha256=digest(destination), image=info, log=str(log.relative_to(folder)),
                    driver_sha256=digest(DRIVER), selected_for_game=False)
                atomic_json(folder/'state.json', state)
            except Exception as exc:
                state['jobs'][job['id']] = {'state': 'failed', 'error': str(exc), 'log': str(log.relative_to(folder))}
                atomic_json(folder/'state.json', state)
                raise
            completed += 1
    print(f'후보 {completed}건 저장. review로 확인한다. 게임에는 적용하지 않았다.')
    return 0


def retry(folder, key, dependents):
    folder, plan, state = load(folder)
    by_id = {j['id']: j for j in plan['jobs']}
    if key not in by_id:
        raise ValueError('계획에 없는 작업')
    keys = {key}
    if dependents:
        for job in plan['jobs']:
            if set(job['dependencies']) & keys:
                keys.add(job['id'])
    with safari_lock():
        archive = folder/'archive'/datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%S%fZ')
        receipts = {}
        for name in keys:
            job = by_id[name]
            path = target(folder, job['output'])
            if path.exists():
                backup = archive/job['output']
                backup.parent.mkdir(parents=True, exist_ok=True)
                path.replace(backup)
            receipts[name] = state['jobs'].pop(name, None)
        atomic_json(archive/'receipts.json', receipts)
        atomic_json(folder/'state.json', state)
    print(f'{len(keys)}작업의 기존 후보·기록을 별도 보관했다. run으로 다시 생성한다.')


def review(folder):
    folder, plan, state = load(folder)
    by_id = {j['id']: j for j in plan['jobs']}
    out = folder/'review'
    out.mkdir(exist_ok=True)
    font_path = Path('/System/Library/Fonts/AppleSDGothicNeo.ttc')
    font = ImageFont.truetype(str(font_path), 13) if font_path.exists() else ImageFont.load_default()
    report, entries = [], []
    for job in plan['jobs']:
        path = target(folder, job['output'])
        row = {'id': job['id'], 'status': job_status(folder, job, state, by_id),
               'selected_for_game': False, 'review': []}
        if path.exists():
            try:
                info = image_info(path)
                row.update(info)
                if info['size'] != job['requested_size']:
                    row['review'].append('요청 캔버스와 크기 다름. 자동 확대·축소하지 않음')
                if job['kind'] != 'occlusion' and not info['transparent_pixels']:
                    row['review'].append('투명 배경 아님. 배경 제거·테두리 확인 필요')
                if job['kind'] == 'occlusion':
                    with Image.open(path) as im:
                        colors = im.convert('RGB').getcolors(3)
                        if colors is None or any(color not in ((0, 0, 0), (255, 255, 255)) for _, color in colors):
                            row['review'].append('가림 마스크에 흑백 외 색·회색 있음')
                    body = target(folder, by_id[job['dependencies'][0]]['output'])
                    if body.exists() and image_info(body)['size'] != info['size']:
                        row['review'].append('몸체와 가림 마스크의 캔버스 크기 불일치')
                row['review'].append('몸 비율·화풍·부착점·손발·가림은 수동 확인 필요')
                entries.append((job, path))
            except Exception as exc:
                row['review'].append(f'이미지 해석 실패: {exc}')
        report.append(row)
    for start in range(0, len(entries), 16):
        sheet = Image.new('RGB', (1024, 1152), '#cccccc')
        draw = ImageDraw.Draw(sheet)
        for k, (job, path) in enumerate(entries[start:start+16]):
            x, y = k % 4*256, k//4*288
            with Image.open(path) as im:
                im = im.convert('RGBA')
                im.thumbnail((240, 240))
                sheet.paste(im, (x+(256-im.width)//2, y+38+(240-im.height)//2), im)
            draw.text((x+5, y+4), job['id'], font=font, fill='black')
        sheet.save(out/f'candidates_{start//16+1:03}.png')
    atomic_json(out/'report.json', report)
    print(f'후보 {len(entries)}건 검토 자료: {out}. 자동 합격·게임 적용 없음.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=DEFAULT_OUT, help='후보·계획·기록 폴더')
    sub = parser.add_subparsers(dest='command', required=True)
    p = sub.add_parser('prepare', help='계획·요청문·부착점 빈 양식만 생성')
    p.add_argument('--reference', type=Path, default=ROOT/'art/gpt_h1/IDLE0.png')
    p.add_argument('--views', nargs='+', choices=list(VIEWS), default=list(VIEWS)[:3])
    p = sub.add_parser('run', help='사파리 ChatGPT에서 순차 생성·이어 실행')
    p.add_argument('--scope', choices=['all', 'reference', 'hair', 'body', 'celebration'], default='all')
    p.add_argument('--only', nargs='+', help='작업 이름 지정. 필요한 참조 작업도 포함')
    p.add_argument('--limit', type=int, default=1, help='이번 실행 생성 수. 0이면 선택 범위 전부')
    sub.add_parser('status', help='계획·진행 상태')
    sub.add_parser('review', help='확대 시트와 수동 검토 항목 생성')
    p = sub.add_parser('retry', help='기존 결과를 별도 보관하고 재시도 준비')
    p.add_argument('job')
    p.add_argument('--dependents', action='store_true', help='해당 참조에서 파생된 후보도 별도 보관')
    args = parser.parse_args()
    try:
        if args.command == 'prepare':
            prepare(args.out, list(dict.fromkeys(args.views)), args.reference)
        elif args.command == 'run':
            if args.limit < 0:
                raise ValueError('생성 수는 0 이상이어야 한다.')
            return run(args.out, args.scope, args.only, args.limit)
        elif args.command == 'retry':
            retry(args.out, args.job, args.dependents)
        elif args.command == 'review':
            review(args.out)
        else:
            folder, plan, state = load(args.out)
            by_id = {j['id']: j for j in plan['jobs']}
            counts = Counter(job_status(folder, j, state, by_id) for j in plan['jobs'])
            kinds = {'reference': '공통 기준', 'hair': '머리카락 부품', 'body': '기존 자세 몸체',
                     'cheer': '새 만세 몸체', 'hifive': '새 하이파이브 몸체', 'occlusion': '가림 마스크'}
            labels = {'candidate': '생성 후보', 'pending': '실행 가능', 'waiting': '참조 대기',
                      'stale': '참조나 결과 변경', 'untracked': '이력 없는 파일', 'missing_reference': '참조 누락'}
            print('작업 종류:', {kinds[k]: n for k, n in Counter(j['kind'] for j in plan['jobs']).items()})
            print('진행 상태:', {labels[k]: n for k, n in counts.items()})
            for name, receipt in state['jobs'].items():
                if receipt.get('state') in ('rate_limited', 'failed'):
                    print('마지막 중단 작업:', name, '한도 도달' if receipt['state'] == 'rate_limited' else '실패', receipt.get('log'))
            print('부착점 측정 양식:', folder/'attachment_hooks.json')
    except (ValueError, OSError, subprocess.TimeoutExpired) as exc:
        print('중단:', exc, file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
