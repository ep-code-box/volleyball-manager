"""실제 엔진 키와 보행 주기를 바탕으로 앞뒤 참조가 있는 중간 원화 작업을 만든다."""
import re
import hashlib


ENGINE_CLIPS = ['pass', 'dig', 'dive', 'set', 'backset', 'jumpset', 'underset',
                'spike', 'quick', 'tip', 'roll', 'push', 'block', 'softblock',
                'serve_spike', 'serve_jf', 'serve_float', 'digknee', 'diglow',
                'digside', 'dighigh', 'diveroll', 'pancake', 'passlow', 'passchest']
BRIDGES = [('idle_walk', 'IDLE0', 'WALK0', .24),
           ('walk_idle', 'WALK4', 'IDLE0', .24),
           ('walk_run', 'WALK0', 'RUN0', .24),
           ('run_walk', 'RUN3', 'WALK4', .28),
           ('walk_defense', 'WALK4', 'DIG0', .28),
           ('defense_walk', 'DIG0', 'WALK0', .28),
           ('dig_idle', 'DIG_RECOVER', 'IDLE0', .25),
           ('set_idle', 'SET_RECOVER', 'IDLE0', .25),
           ('block_walk', 'BLOCK_LAND', 'WALK0', .28),
           ('spike_walk', 'SPIKE_LAND', 'WALK0', .28),
           ('carry_bounce', 'CARRY2', 'BOUNCE', .30),
           ('cheer_walk', 'CHEER_NEW5', 'WALK0', .28),
           ('hifive_idle', 'HIFIVE5', 'IDLE0', .24)]


def frame_job(pose):
    return 'body/'+pose


def base_tracks(root, plan):
    source = (root/'source/view.c').read_text()
    header = (root/'source/sprite_data.h').read_text()
    aliases = dict(re.findall(r'^#define FR_(\w+) FR_(\w+)', header, re.M))
    jobs = {j['id'] for j in plan['jobs']}

    def resolve(name):
        seen = set()
        while name in aliases:
            if name in seen:
                raise ValueError('대체 자세 순환')
            seen.add(name)
            name = aliases[name]
        if frame_job(name) not in jobs:
            raise ValueError(f'중간 동작 참조 몸체 없음: {name}')
        return name

    tracks = []
    for clip in ENGINE_CLIPS:
        match = re.search(r'static const KF k_'+clip+r'\[\]\s*=\s*\{(.*?)\};', source, re.S)
        if not match:
            raise ValueError(f'엔진 동작 표 없음: {clip}')
        nodes = [{'time': float(time.rstrip('f')), 'job': frame_job(resolve(name))}
                 for time, name in re.findall(r'\{\s*(-?[\d.]+f?)\s*,\s*FR_(\w+)\s*\}', match[1])]
        if not nodes:
            raise ValueError(f'동작 시간 해석 실패: {clip}')
        anchor = next(n for n in reversed(nodes) if n['time'] <= 0)
        tracks.append(dict(id=clip, kind='body', nodes=nodes, loop=False,
                           contacts=[{'time': 0.0, 'job': anchor['job'], 'hold': [min(-.055, anchor['time']), .075]}],
                           timing='엔진 원래 키 시간. 접촉 주변에는 새 키를 넣지 않는다.'))
    phases = [0, .14, .30, .46, .50, .64, .80, .96, 1.0]
    for name, prefix, duration in [('walk', 'WALK', 1.08), ('carry', 'CARRY', 1.12), ('run', 'RUN', .66)]:
        times = phases if prefix != 'RUN' else [i/6 for i in range(7)]
        count = 8 if prefix != 'RUN' else 6
        order = list(range(8)) if prefix != 'RUN' else [0,4,1,2,5,3]
        tracks.append(dict(id=name, kind='body', loop=True, contacts=[],
                           nodes=[{'time': round(t*duration, 6), 'job': frame_job(f'{prefix}{order[i%count]}')}
                                  for i, t in enumerate(times)],
                           timing='검토용 시간. 실제 보행은 이동 거리 위상에 연결한다.',
                           distance_per_cycle=1.08 if prefix == 'WALK' else (1.12 if prefix == 'CARRY' else 2.28)))
    tracks += [dict(id='cheer_new', kind='body', loop=False, contacts=[],
                    nodes=[{'time': t, 'job': frame_job(f'CHEER_NEW{i}')}
                           for i, t in enumerate([0, .15, .30, .43, .68, .95])],
                    timing='새 만세 검토용. 도약·착지는 엔진 점프와 함께 조정한다.'),
               dict(id='hifive', kind='body', loop=False,
                    nodes=[{'time': t, 'job': frame_job(f'HIFIVE{i}')}
                           for i, t in enumerate([-.32, -.18, -.07, 0, .12, .35])],
                    contacts=[{'time': 0, 'job': frame_job('HIFIVE3'), 'hold': [-.055, .075]}],
                    timing='새 하이파이브 검토용. 손 맞대는 순간은 고정한다.')]
    for name, left, right, duration in BRIDGES:
        tracks.append(dict(id=name, kind='body', loop=False, contacts=[],
                           nodes=[{'time': 0, 'job': frame_job(left)}, {'time': duration, 'job': frame_job(right)}],
                           timing='동작 종류 전환 검토용. 즉시 자세를 바꾸지 않고 체중을 옮긴다.'))
    for style in range(4):
        for view in plan['views']:
            prefix = f'hair/h{style}/{view}/back_'
            tracks.append(dict(id=f'hair_h{style}_{view}', kind='hair', loop=True, contacts=[],
                               nodes=[{'time': t, 'job': prefix+s} for t, s in
                                      [(0, 'rest'), (.22, 'left'), (.44, 'right'), (.66, 'rest')]],
                               timing='묶음 흔들림 검토용. 실사용은 이동·착지의 관성에 연결하며 일정 반복을 강제하지 않는다.'))
    return tracks


def build_detail(root, plan, samples, common, body_rule):
    if not 1 <= samples <= 6:
        raise ValueError('구간별 중간 프레임 수는 1~6장이어야 한다.')
    tracks = base_tracks(root, plan)
    jobs, prompts, hooks, reused, generated = [], {}, {}, {}, {}
    existing = {j['id']: j for j in plan['jobs']}
    style = str(root/'art/ref/style_ok_sheet.png')

    def original(key):
        while existing[key].get('reuse'):
            key = existing[key]['reuse']
        return key

    def add(key, kind, prompt, dependencies, pose):
        job = dict(id=key, kind=kind, dependencies=dependencies,
                   references=[style], inputs=[{'file': style}]+[{'job': dep} for dep in dependencies],
                   output=f'candidates/{key}.png', prompt=f'prompts/{key}.txt', pose=pose,
                   requested_size=[1024, 1024], motion_tracks=[])
        jobs.append(job)
        generated[key] = job
        prompts[job['prompt']] = common+prompt

    for track in tracks:
        nodes, expanded = track['nodes'], []
        skipped = []
        for index, (left, right) in enumerate(zip(nodes, nodes[1:])):
            expanded.append(dict(left, generated=False))
            if right['time'] <= left['time']:
                raise ValueError(f'{track["id"]}: 키 시간 역전')
            if original(left['job']) == original(right['job']):
                continue
            # 60Hz보다 촘촘한 그림을 만들려고 원래 짧은 착지 시간을 늘리지 않는다.
            steps = min(samples, max(0, int((right['time']-left['time']+1e-8)*60)-1))
            for sample in range(1, steps+1):
                alpha = sample/(steps+1)
                time = left['time']+(right['time']-left['time'])*alpha
                if any(c['time']+c['hold'][0] <= time <= c['time']+c['hold'][1] for c in track['contacts']):
                    skipped.append(round(time, 6))
                    continue
                # 같은 자세 쌍의 같은 중간 모양은 공유하되 재생 시간은 동작별로 보존한다.
                signature = (track['kind'], left['job'], right['job'], sample, steps)
                if signature in reused:
                    key, pose = reused[signature]
                else:
                    left_name, right_name = left['job'].removeprefix('body/'), right['job'].removeprefix('body/')
                    safe = lambda s: s.replace('/', '_')
                    pose = f'IB_{safe(left_name)}__{safe(right_name)}_{sample}of{steps}'
                    key = ('inbetween/' if track['kind'] == 'body' else 'hair_between/')+pose
                    main_reference = 'reference/body' if track['kind'] == 'body' else existing[left['job']]['dependencies'][0]
                    deps = [main_reference, left['job'], right['job']]
                    percent = alpha*100
                    intent = (f'셋째 첨부가 시작, 넷째 첨부가 끝 자세다. 그 사이 시간의 {percent:.2f}% 지점 한 장만 그린다. '
                              '두 그림을 반투명으로 겹치거나 픽셀을 늘이는 보간이 아니다. 실제 관절이 이어지는 중간 자세다. '
                              '시작과 끝의 인물·두개골·뼈 길이·캔버스·부착 기준점은 유지한다. '
                              '중간 키마다 멈췄다 출발하는 완급을 새로 넣지 않는다. 속도와 체중 이동을 연속으로 잇는다. ')
                    body_motion = (
                              '손목·팔꿈치·발끝은 자연스러운 곡선을 따라 움직이고, 무릎·팔꿈치를 반대로 꺾지 않는다. '
                              '지지발이 바닥에 붙어 있는 동안 발 위치를 미끄러뜨리지 말고 뒤꿈치→발바닥→발끝 순서를 지킨다. '
                              '비행과 착지에서는 몸을 접었다 펴며 충격을 흡수한다. 루트 이동·점프 높이는 엔진이 담당하므로 '
                              '그림 전체를 옮기거나 확대·축소해 동작을 만들지 않는다. 손·다리·얼굴의 잔상이나 중복 윤곽은 없다. ')
                    if track['kind'] == 'body':
                        if track['id'] in ('hifive', 'hifive_idle'):
                            body_motion += (' 하이파이브는 앞뒤 그림에서 같은 한쪽 팔만 움직인다. '
                                            '내려둔 반대 팔은 몸 옆 아래에 유지한다. 양팔 만세나 자기 두 손 맞대기로 바꾸지 않는다.')
                        add(key, 'inbetween', body_rule+intent+body_motion, deps, pose)
                        add('occlusion/'+pose, 'occlusion',
                            '둘째 첨부 중간 몸체와 같은 캔버스의 흑백 가림 마스크만 그린다. '
                            '머리카락보다 앞에 오는 팔·손·장비 영역은 흰색, 나머지는 검정이다. '
                            '원래 몸체의 위치·모양을 바꾸지 않는다. 해당 영역이 없으면 전부 검정이다. '
                            '몸체 그림·얼굴·회색·글씨는 그리지 않는다.', [key], pose)
                        hooks[pose] = {'body': f'candidates/{key}.png',
                                       'occlusion_mask': f'candidates/occlusion/{pose}.png',
                                       'head_view': None, 'head_pivot': None, 'head_angle_deg': None,
                                       'head_scale': None, 'root_pivot': None, 'hand_contacts': None,
                                       'occlusion_reviewed': False, 'between': [left['job'], right['job']],
                                       'fraction': alpha, 'support_foot': None}
                    else:
                        add(key, 'hair_between',
                            '둘째 첨부는 기준 두피, 셋째·넷째는 머리카락 부품의 시작·끝이다. '
                            '결과는 두 부품 사이 머리카락만이다. 얼굴·피부·몸체를 그리지 않는다. '
                            '투명 1024×1024 캔버스와 부착 피벗을 그대로 유지한다. 묶음 끝이 뿌리보다 늦게 따라오고 '
                            '머리카락 길이·양은 유지한다. 머리에 붙은 부분은 움직이거나 커지지 않는다. '
                            f'셋째 시작에서 넷째 끝으로 가는 시간의 {percent:.2f}% 지점 한 장이다. '
                            '두 부품을 반투명으로 겹치지 말고 중간 곡선 모양을 그린다. 잔상·중복 묶음은 없다. '
                            '각 중간 키에서 다시 멈추거나 부품 전체를 회전·확대하는 방식으로 흔들림을 만들지 않는다.',
                            deps, pose)
                    reused[signature] = key, pose
                for related in [key, 'occlusion/'+pose]:
                    if related in generated and track['id'] not in generated[related]['motion_tracks']:
                        generated[related]['motion_tracks'].append(track['id'])
                expanded.append({'time': round(time, 6), 'job': key, 'generated': True, 'fraction': alpha})
        expanded.append(dict(nodes[-1], generated=False))
        for contact in track['contacts']:
            anchor = next(n for n in reversed(expanded) if n['time'] <= contact['time'])
            if anchor['job'] != contact['job']:
                raise ValueError(f'{track["id"]}: 중간 키가 접촉 자세를 바꿈')
        track['frames'] = expanded
        track['skipped_contact_times'] = skipped
    # 공통 몸체·원래 양 끝은 기존 큐에 있고, 새 마스크는 중간 그림 뒤에 생성된다.
    return {'version': 1, 'samples_per_interval': samples,
            'engine_sources': {str(p.relative_to(root)): hashlib.sha256(p.read_bytes()).hexdigest()
                               for p in [root/'source/view.c', root/'source/sprite_data.h']},
            'note': '원래 키 시간·접촉 고정. 미래 엔진 적용 전 원화·루트·손발·머리 부착을 검토할 제작 계획.',
            'tracks': tracks}, jobs, prompts, hooks
