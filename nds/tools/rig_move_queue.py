#!/usr/bin/env python3
"""v0.3 3단계 (docs/PLAN_v0.3.0.md 축 C1): 빌려 쓰던 이동 그림 14장을 진짜로.
  가볍게 뛰기 6장(지금은 달리기 재사용) · 뒷걸음 4장(지금은 걷기 거꾸로) · 게걸음 4장(지금은 걷기)

리그(rig_proto.py)로 프레임마다 밑그림을 만들고, 팔다리 앞뒤·가림 설명과 함께 ChatGPT(사파리)에 한 장씩 보낸다.
  python3 tools/rig_move_queue.py guides          → art/rig/move/guide/*.png + 확인용 시트 (사용량 안 씀)
  python3 -u tools/rig_move_queue.py send [이름…]  → art/rig/move/<이름>.png (이미 있으면 건너뜀, 한도면 멈춤)
이름: jog_f0~5, back_f0~3, shuf_f0~3
"""
import sys, os, math, subprocess
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
sys.path.insert(0, str(Path(__file__).resolve().parent))
import rig_proto as R

root = Path(__file__).resolve().parents[1]
OUT = root / 'art/rig/move'
GUIDE = OUT / 'guide'
D = math.radians
deg = math.degrees

def key(legs_n, legs_f, arm_n, arm_f, lean):
    """다리 (허벅지 앞 각, 무릎 굽힘), 팔 (위팔 앞 각, 팔꿈치 굽힘): 모두 수직 기준 도, 앞(+). lean: 상체 앞숙임 도"""
    def leg(th, kn): return D(90 - th), D(90 - (th - kn))
    nth, nsh = leg(*legs_n); fth, fsh = leg(*legs_f)
    return {'torso': D(-90 + lean), 'head': R.BA['head'] + D(lean * 0.25),
            'nthigh': nth, 'nshin': nsh, 'fthigh': fth, 'fshin': fsh,
            'nuarm': D(90 - arm_n[0]), 'nfarm': D(90 - (arm_n[0] + arm_n[1])),
            'fuarm': D(90 - arm_f[0]), 'ffarm': D(90 - (arm_f[0] + arm_f[1]))}

def bob_of(keys):
    Lt, Ls = R.BL['thigh'], R.BL['shin']
    depth = lambda a, b: Lt * math.sin(a) + Ls * math.sin(b)
    return [max(depth(A['nthigh'], A['nshin']), depth(A['fthigh'], A['fshin'])) for A in keys]

# ── 가볍게 뛰기: 달리기(rig_proto.GAIT_LEG)를 보폭·무릎 올림·팔 흔들기를 줄여서. 상체 거의 세움 ──
def jog_keys():
    keys = []
    for i in range(8):
        t = i / 8
        th, kn = R.GAIT_LEG[i]; th2, kn2 = R.GAIT_LEG[(i + 4) % 8]
        c = -math.cos(2 * math.pi * t - R.PHI)               # 팔은 같은 쪽 허벅지와 반대 박자
        arm = lambda c: (-3 + 28 * c, 80 + 10 * c * c)          # 위팔 ±28°, 팔꿈치 거의 직각 유지 (달리기 ±45°)
        keys.append(key((th * 0.65, kn * 0.5), (th2 * 0.65, kn2 * 0.5), arm(c), arm(-c), 3 + 0.8 * math.cos(4 * math.pi * (t - 1 / 8))))
    return keys

# ── 뒷걸음: 네트를 본 채 뒤로. 무릎 굽힌 수비 자세로 짧게, 발끝부터 뒤로 딛는다. 팔은 몸 앞에서 거의 고정 ──
BACK_LEG = [(-6, 50), (8, 62), (22, 58), (10, 68)]          # 화면 쪽 다리: 뒤로 뻗어 딛기 → 체중 → 앞으로 남김 → 당겨 옴
def back_keys():
    arm = (22, 75)
    keys = []
    for i in range(4):
        n = BACK_LEG[i]; f = BACK_LEG[(i + 2) % 4]
        keys.append(key(n, f, (arm[0] + 4 * (n[0] > f[0]), arm[1]), (arm[0] - 2, arm[1] + 5), 14))
    return keys

# ── 게걸음: 네트를 본 채 코트 폭 방향(화면 깊이)으로. 옆모습에서는 두 다리가 거의 겹친 낮은 자세로,
#    벌림 → 모음 → 살짝 뜸 → 벌림. 손은 리시브 준비처럼 허리 앞 ──
SHUF = [((42, 78), (34, 66), 0), ((48, 88), (46, 84), 0), ((36, 62), (36, 64), 6), ((44, 82), (30, 60), 2)]
def shuf_keys():
    keys = []
    for n, f, hop in SHUF:
        A = key(n, f, (25, 70), (20, 75), 22); keys.append((A, hop))
    return keys

LEGTXT = {
    'jog': ['앞발이 막 착지, 무릎 살짝 굽힘', '디딤발에 체중(무릎 약 25° 굽힘)', '디딤발로 가볍게 차고 나감', '두 발이 바닥 바로 위, 찬 다리 뒤꿈치가 살짝 올라감', '앞다리를 짧게 뻗어 착지 준비', '반대발 착지'],
    'back': ['화면 쪽 발이 뒤로 뻗어 발끝부터 딛음', '두 발에 체중, 무릎 굽힌 낮은 자세', '화면 쪽 발이 앞에 남고 먼 쪽 발이 뒤로 감', '화면 쪽 발을 몸 아래로 당겨 옴'],
    'shuf': ['두 발을 어깨너비 넘게 벌린 낮은 자세(옆에서 보면 두 다리가 조금 어긋나 겹침)', '두 발을 모으며 무릎을 더 굽힘', '두 발이 바닥에서 살짝 뜸(몇 cm)', '다시 벌리며 착지'],
}
DESC = {
    'jog': '가볍게 뛰기(조깅, 코트 안 짧은 이동): 달리기보다 보폭이 작고 무릎을 덜 올리며 상체는 거의 세움(약 3°), 팔꿈치는 거의 직각으로 작게 흔듦, 표정 편안',
    'back': '뒷걸음(네트 쪽인 오른쪽을 본 채 왼쪽 뒤로 물러남): 상체를 약 14° 앞으로 숙이고 무릎 굽힌 수비 자세, 보폭 짧게, 두 팔은 몸 앞 허리 높이에서 팔꿈치를 굽혀 준비(흔들지 않음), 시선은 오른쪽 앞',
    'shuf': '게걸음(사이드 셔플, 네트 쪽인 오른쪽을 본 채 몸 옆으로 이동 — 그림에서는 화면 안쪽·바깥쪽으로 움직이는 중): 엉덩이를 낮춘 리시브 준비 자세, 상체 약 22° 앞숙임, 두 손은 허리 앞에서 벌려 준비, 발은 교차하지 않음',
}

def frames():
    """(이름, 각도, 골반 높이) 목록"""
    out = []
    jk = jog_keys(); jb = bob_of(jk)
    for k in range(6):
        A, b = R.interp(jk, jb, k / 6); out.append((f'jog_f{k}', A, b))
    bk = back_keys(); bb = bob_of(bk)
    for k in range(4): out.append((f'back_f{k}', bk[k], bb[k]))
    sk = shuf_keys(); sb = bob_of([a for a, _ in sk])
    for k in range(4): out.append((f'shuf_f{k}', sk[k][0], sb[k] + sk[k][1] * 4))
    return out

W, H = R.meta['size']; GB = R.J['ankB'][1]; CX = R.J['hip'][0] + 350
def render(A, b):
    c = Image.new('RGBA', (W + 700, H), (255, 255, 255, 255))
    R.pose(c, A, np.array([CX, GB - b - (R.J['hipB'][1] - R.J['hip'][1])]))
    return c.convert('RGB').crop((CX - 700, 0, CX + 700, H))

def check(name, A):
    """같은 쪽 팔다리가 같이 앞으로 나가면 멈춤 (걷기·뛰기만: 뒷걸음·게걸음은 팔을 고정)"""
    if not name.startswith('jog'): return
    dl = A['fthigh'] - A['nthigh']; da = A['fuarm'] - A['nuarm']
    assert dl * da <= 0 or abs(dl) < D(8) or abs(da) < D(8), f'{name}: 같은 쪽 팔다리가 같이 나감'

def message(name, A):
    kind, k = name.split('_f')[0], int(name.split('_f')[1])
    nth, fth = 90 - deg(A['nthigh']), 90 - deg(A['fthigh'])
    nua, fua = 90 - deg(A['nuarm']), 90 - deg(A['fuarm'])
    legfront = '앞' if nth > fth + 3 else ('뒤' if nth < fth - 3 else '거의 같은 위치(겹침)')
    top = f'가장 중요(반드시 지킬 것): 화면 쪽 다리(허벅지가 다른 다리 앞에 겹쳐 보이는 다리)는 {legfront}. '
    if kind == 'jog':
        top += f"화면 쪽 팔(어깨가 몸통 위로 보이는 팔)은 {'앞' if nua > fua else '뒤'}. 반대쪽 팔다리가 같이 나간다. "
    return (top + '첨부 1 = 캐릭터·비율 기준(8.5등신, 머리 키우지 말 것). 첨부 2 = 이 동작 한 순간의 자세 밑그림(오려 붙인 인형). '
            f'동작: {DESC[kind]}. 이 순간의 다리: {LEGTXT[kind][k]}. '
            '첨부 2 의 자세를 그대로, 첨부 1 의 캐릭터로 한 명만 크게, 같은 화풍·선 굵기·볼륨으로 완성해 주세요. '
            '해부학 정확히: 팔 2개·다리 2개·손 2개. 팔이 몸통 윤곽을 뭉개지 않게, 작게 줄여도 상체·팔·다리가 분명히 읽히게. '
            '같은 복장(빨강·검정 민소매 글자 없음, 검정 스판, 흰 팔꿈치 보호대, 검정 무릎 보호대, 흰 양말·운동화). '
            '공·네트·바닥·그림자·글자 없음, 순백 배경, 몸 전체가 잘리지 않게.')

def guides():
    GUIDE.mkdir(parents=True, exist_ok=True)
    fs = frames(); thumbs = []
    for name, A, b in fs:
        check(name, A)
        im = render(A, b); im.resize((1024, int(1024 * im.height / im.width))).save(GUIDE / f'{name}.png')
        (GUIDE / f'{name}.txt').write_text(message(name, A))
        t = im.resize((280, int(280 * im.height / im.width))); d = ImageDraw.Draw(t); d.text((6, 6), name, fill=(200, 0, 0))
        thumbs.append(t)
    rows = [thumbs[0:6], thumbs[6:10], thumbs[10:14]]
    th = thumbs[0].height; sheet = Image.new('RGB', (280 * 6, th * 3), 'white')
    for r, row in enumerate(rows):
        for c, t in enumerate(row): sheet.paste(t, (c * 280, r * th))
    sheet.save(GUIDE / 'sheet.png')
    print('밑그림', len(fs), '장 →', GUIDE / 'sheet.png')

def send(names):
    fs = {n: (A, b) for n, A, b in frames()}
    for n in names or list(fs):
        out = OUT / f'{n}.png'; g = GUIDE / f'{n}.png'
        if out.exists(): print(n, '있음', flush=True); continue
        if not g.exists(): print(n, '밑그림 없음 (guides 먼저)'); sys.exit(1)
        r = subprocess.run(['python3', '-u', 'tools/gpt/gpt_edit.py', f'art/rig/parts/base_side_2.png,{g}', message(n, fs[n][0]), str(out)],
                           cwd=root, capture_output=True, text=True, env={**os.environ, 'NEWCHAT': '1'})
        if r.returncode == 9 or '한도' in r.stdout: print('ChatGPT 이미지 한도 — 큐 멈춤', flush=True); sys.exit(9)
        print(n, '받음' if out.exists() else '실패 ' + (r.stdout + r.stderr)[-200:].replace('\n', ' '), flush=True)

if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else 'guides'
    guides() if cmd == 'guides' else send(sys.argv[2:])
