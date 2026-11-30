#!/usr/bin/env python3
"""v0.3.0 0단계 시제품: 조각(rig_cut.py 결과)을 관절 각도로 조립해 달리기 한 주기를 그린다.
각도 = 기존 원화 달리기 6장(gpt_h0 RUN0,4,1,2,5,3)의 OpenPose 관절에서 측정, 뼈 길이·머리 크기 = 새 기준 그림 고정.
사이 자세는 주기형 Catmull-Rom 각도 보간. 먼 쪽 팔다리 = 가까운 쪽 조각을 어둡게.
  python3 tools/rig_proto.py <kpall.json> <출력폴더>
"""
import json, sys, itertools, math
from pathlib import Path
import numpy as np
from PIL import Image, ImageEnhance

root = Path(__file__).resolve().parents[1]
cut = root / 'art/rig/parts/cut'
meta = json.load(open(cut / 'parts.json'))
J = {k: np.array(v) for k, v in meta['joints'].items()}
parts = {k: Image.open(cut / f'{k}.png') for k in meta['parts']}
box = {k: meta['parts'][k]['box'] for k in meta['parts']}
ang = lambda v: math.atan2(v[1], v[0])
LEAN = 0.22   # 라디안, 달리기 앞숙임 추가

# 기준 그림 뼈 (가까운 다리 = B, 팔은 하나)
hand = J['wri']
BASE = {
    'torso': (J['hip'], J['neck']), 'head': (J['neck'], J['nose']),
    'uarm': (J['sho'], J['elb']), 'farm': (J['elb'], J['wri']),
    'thigh': (J['hipB'], J['kneeB']), 'shin': (J['kneeB'], J['ankB']),
}
BA = {k: ang(b - a) for k, (a, b) in BASE.items()}
BL = {k: np.linalg.norm(b - a) for k, (a, b) in BASE.items()}
PART = {'torso': 'torso', 'head': 'head', 'uarm': 'uarm', 'farm': 'farm', 'thigh': 'thighB', 'shin': 'shinB'}
# 몸통 안에서 어깨·엉덩이 붙는 자리 (몸통 좌표계 오프셋)
off_sho = J['sho'] - J['hip']; off_hipB = J['hipB'] - J['hip']; off_neck = J['neck'] - J['hip']

def rot(v, a):
    c, s = math.cos(a), math.sin(a); return np.array([c * v[0] - s * v[1], s * v[0] + c * v[1]])

def place(canvas, key, pivot_base, pivot_world, delta, dark=0.0):
    """조각 key 를 기준 그림의 pivot_base 점이 pivot_world 로 가게, delta 라디안 돌려 그린다."""
    im = parts[PART.get(key, key)]
    if dark:
        rgb = ImageEnhance.Brightness(im.convert('RGB')).enhance(1 - dark); im = Image.merge('RGBA', (*rgb.split(), im.split()[3]))
    x0, y0 = box[PART.get(key, key)][:2]
    px, py = pivot_base[0] - x0, pivot_base[1] - y0
    # PIL rotate 는 반시계(화면 기준) 각도. 화면 y 아래 → 시계방향이 +delta 이므로 -deg
    w, h = im.size
    pad = int(math.hypot(w, h)) + 2
    big = Image.new('RGBA', (pad * 2, pad * 2))
    big.paste(im, (int(pad - px), int(pad - py)))
    big = big.rotate(-math.degrees(delta), resample=Image.BICUBIC, center=(pad, pad))
    canvas.alpha_composite(big, (int(round(pivot_world[0] - pad)), int(round(pivot_world[1] - pad))))

def pose(canvas, A, hip_w):
    """A: 뼈 이름 → 절대 각도 (near/far 팔다리 포함). hip_w: 골반 화면 위치"""
    dT = A['torso'] - BA['torso']
    neck_w = hip_w + rot(off_neck, dT)
    sho_w = hip_w + rot(off_sho, dT)
    hipB_w = hip_w + rot(off_hipB, dT)
    def arm(side, dark):
        du = A[side + 'uarm'] - BA['uarm']; df = A[side + 'farm'] - BA['farm']
        elb_w = sho_w + rot(BASE['uarm'][1] - BASE['uarm'][0], du)
        place(canvas, 'uarm', J['sho'], sho_w, du, dark)
        place(canvas, 'farm', J['elb'], elb_w, df, dark)
    def leg(side, dark):
        dt = A[side + 'thigh'] - BA['thigh']; ds = A[side + 'shin'] - BA['shin']
        knee_w = hipB_w + rot(BASE['thigh'][1] - BASE['thigh'][0], dt)
        place(canvas, 'thigh', J['hipB'], hipB_w, dt, dark)
        place(canvas, 'shin', J['kneeB'], knee_w, ds, dark)
        return knee_w + rot(BASE['shin'][1] - BASE['shin'][0], ds)
    arm('f', 0.12); leg('f', 0.10)
    place(canvas, 'head', J['neck'], neck_w, A['head'] - BA['head'])
    ank = leg('n', 0)
    place(canvas, 'torso', J['hip'], hip_w, dT)
    arm('n', 0)
    return ank

def base_angles():
    A = {'torso': BA['torso'], 'head': BA['head']}
    for s in 'nf':
        for k in ('uarm', 'farm', 'thigh', 'shin'): A[s + k] = BA[k]
    return A

# ---- 원화 달리기 6장 관절 → 각도 ----
def run_keys(kpall):
    d = json.load(open(kpall))
    order = ['RUN0', 'RUN4', 'RUN1', 'RUN2', 'RUN5', 'RUN3']
    K = [np.array([[np.nan, np.nan] if p is None else p for p in d['gpt_h0/' + f][0]]) for f in order]
    def limb(k, ids):
        a, b, c = (k[i] for i in ids); return ang(b - a), ang(c - b)
    # 한 장 안에서는 몸 같은 쪽 팔·다리를 한 묶음으로 (좌우 표시가 바뀌면 팔다리가 같이 바뀐다)
    sides = [((limb(k, (8, 9, 10)), limb(k, (2, 3, 4))), (limb(k, (11, 12, 13)), limb(k, (5, 6, 7)))) for k in K]
    def wrapd(a, b): return abs((a - b + math.pi) % (2 * math.pi) - math.pi)
    def dist(x, y): return sum(wrapd(x[l][q], y[l][q]) for l in (0, 1) for q in (0, 1))
    n = len(K); bestc, bestsw = 1e9, None
    for sw in itertools.product([0, 1], repeat=n):
        A = [sides[i][sw[i]] for i in range(n)]; B = [sides[i][1 - sw[i]] for i in range(n)]
        c = sum(dist(A[i], A[(i + 1) % n]) + dist(B[i], B[(i + 1) % n]) for i in range(n))
        c += 0.5 * sum(dist(A[i], B[(i + n // 2) % n]) for i in range(n))   # 반주기 뒤 반대쪽과 같은 자세
        if c < bestc: bestc, bestsw = c, sw
    NS = [sides[i][bestsw[i]] for i in range(n)]; FS = [sides[i][1 - bestsw[i]] for i in range(n)]
    LA = [x[0] for x in NS]; LB = [x[0] for x in FS]; near_arm = [x[1] for x in NS]; far_arm = [x[1] for x in FS]
    fwd = lambda seq: np.array([math.cos(x[0]) for x in seq])     # 오른쪽을 보므로 + 가 앞
    cn = np.corrcoef(fwd(LA), fwd(near_arm))[0, 1]
    print('좌우 선택', bestsw, '검사: 가까운 다리-같은 쪽 팔 앞뒤 상관', round(cn, 2), '(음수 = 반대로 흔듦, 정상)')
    assert cn < -0.3, '팔다리 짝이 틀림'
    keys = []
    hipy = []; legl = []
    for i, k in enumerate(K):
        hip = (k[8] + k[11]) / 2
        A = {'torso': ang(k[1] - hip), 'head': ang(k[0] - k[1]),
             'nthigh': LA[i][0], 'nshin': LA[i][1], 'fthigh': LB[i][0], 'fshin': LB[i][1],
             'nuarm': near_arm[i][0], 'nfarm': near_arm[i][1], 'fuarm': far_arm[i][0], 'ffarm': far_arm[i][1]}
        A['torso'] += LEAN; A['head'] += LEAN * 0.3      # 달리기 상체 숙임 (원화 측정값이 작게 잡힘)
        keys.append(A); hipy.append(hip[1])
        legl.append(np.linalg.norm(k[9] - k[8]) + np.linalg.norm(k[10] - k[9]))
        legl.append(np.linalg.norm(k[12] - k[11]) + np.linalg.norm(k[13] - k[12]))
    ground = max(max(k[10][1], k[13][1]) for k in K)
    s = (BL['thigh'] + BL['shin']) / np.median(legl)
    bob = [(ground - y) * s for y in hipy]           # 골반 높이 (기준 그림 px)
    return keys, bob


# ---- 보행 자료로 정의한 달리기 한 주기 (원화 측정 대신) ----
# 각도는 화면 세계 기준, 수직에서 앞(+)/뒤(-) 도. 무릎·팔꿈치는 굽힘 도.
# 8구간(12.5%): 착지 → 디딤(가장 낮음) → 차기 → 공중 → 뒤꿈치 올림 → 접어 넘김 → 무릎 올림 → 뻗기
# 사용자 참고 그림(착지 단계: 착지·중간착지·차고나가기 / 걸음 단계: 마무리동작·둔부굴곡·다리내려오기) 기준 코트 달리기
# 한 발이 거의 항상 바닥 (디딤 0~37.5%), 공중 구간은 차고나가기~반대발 착지 사이 아주 짧게
GAIT_LEG = [(20, 15), (5, 35), (-10, 25), (-20, 10), (-10, 90), (15, 110), (35, 95), (35, 40)]
LEAN_DEG = 6
_a = sum(th * math.cos(2 * math.pi * k / 8) for k, (th, _) in enumerate(GAIT_LEG))
_b = sum(th * math.sin(2 * math.pi * k / 8) for k, (th, _) in enumerate(GAIT_LEG))
PHI = math.atan2(_b, _a)   # 가까운 허벅지가 가장 앞으로 나오는 위상 (cos(2πt-PHI) 최대)
def gait_keys():
    D = math.radians
    def leg(i):                                   # (허벅지 각, 정강이 각) 화면 각도
        th, kn = GAIT_LEG[i % 8]
        return D(90 - th), D(90 - (th - kn))
    keys = []
    for i in range(8):
        t = i / 8
        # 팔: 보통 달리기는 팔꿈치가 계속 굽은 채 흔든다 (안쪽각 75~105° 근처, 단거리 전력질주의 '엉덩이 옆에서 폄'은 쓰지 않음)
        # c: +1 앞 끝, -1 뒤 끝. 위팔은 수직에서 앞 45° ~ 뒤 45°
        # 굽힘(=180-안쪽각): 앞 105°(안쪽 75°), 엉덩이 옆 65°(안쪽 115°), 뒤 80°(안쪽 100°)
        def armang(c):   # 사용자 참고 그림 실측(좌우 뒤집어 읽음): 위팔 앞 30~45° / 뒤 35~58°, 팔꿈치 굽힘 앞뒤 끝 70~100°
            # 앞 팔은 아래팔을 세워 손이 가슴 높이, 뒤 팔은 팔꿈치를 뒤로 빼고 손은 허리 옆 → 위팔 -5+45c, 굽힘 60+25c²
            return -5 + 45 * c, 60 + 25 * c * c
        # 팔은 같은 쪽 허벅지와 정반대 박자: 허벅지 각 곡선의 기본 주기 위상 PHI 를 구해 그 반대로
        cn = -math.cos(2 * math.pi * t - PHI)
        ua, el = armang(cn)                                     # 가까운 팔: 가까운 허벅지가 가장 앞일 때 가장 뒤
        ua2, el2 = armang(-cn)                                  # 먼 팔: 반대
        lean = LEAN_DEG + 1.0 * math.cos(4 * math.pi * (t - 1 / 8))  # 디딤 때 조금 더 숙임
        A = {'torso': D(-90 + lean), 'head': BA['head'] + D(lean * 0.25),
             'nthigh': leg(i)[0], 'nshin': leg(i)[1], 'fthigh': leg(i + 4)[0], 'fshin': leg(i + 4)[1],
             'nuarm': D(90 - ua), 'nfarm': D(90 - (ua + el)), 'fuarm': D(90 - ua2), 'ffarm': D(90 - (ua2 + el2))}
        keys.append(A)
    # 골반 높이: 디딤 구간(0~25%, 50~75%)은 딛는 발목이 바닥에 닿게, 공중은 두 발보다 조금 위
    Lt, Ls = BL['thigh'], BL['shin']
    def depth(a_th, a_sh): return Lt * math.sin(a_th) + Ls * math.sin(a_sh)
    bob = []
    for i, A in enumerate(keys):
        dn, df = depth(A['nthigh'], A['nshin']), depth(A['fthigh'], A['fshin'])
        bob.append(max(dn, df))          # 키 자세마다 한 발이 바닥: 더 아래로 뻗은 발목이 바닥에 닿게
    for i, A in enumerate(keys):   # 검사: 더 앞에 나온 다리 쪽 팔이 뒤 (같은 쪽 팔다리가 같이 나가면 멈춤)
        dl = A['fthigh'] - A['nthigh']; da = A['fuarm'] - A['nuarm']   # 화면 각: 작을수록 앞
        assert dl * da <= 0 or abs(dl) < math.radians(8) or abs(da) < math.radians(8), f'키 {i}: 같은 쪽 팔다리가 같이 나감'
    return keys, bob

def interp(keys, bob, t):
    """t: 0~1 주기 위치. 주기형 Catmull-Rom (각도는 펼쳐서)"""
    n = len(keys); x = t * n; i = int(math.floor(x)) % n; u = x - math.floor(x)
    idx = [(i - 1) % n, i, (i + 1) % n, (i + 2) % n]
    def cr(p0, p1, p2, p3):
        return 0.5 * ((2 * p1) + (-p0 + p2) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u * u + (-p0 + 3 * p1 - 3 * p2 + p3) * u ** 3)
    A = {}
    for k in keys[0]:
        v = [keys[j][k] for j in idx]
        for q in range(1, 4):                         # 펼치기
            while v[q] - v[q - 1] > math.pi: v[q] -= 2 * math.pi
            while v[q] - v[q - 1] < -math.pi: v[q] += 2 * math.pi
        A[k] = cr(*v)
    return A, cr(*[bob[j] for j in idx])

if __name__ == '__main__':
    kpall, outd = sys.argv[1], Path(sys.argv[2]); outd.mkdir(parents=True, exist_ok=True)
    W, H = meta['size']
    ground_base = J['ankB'][1]
    stand_hip = ground_base - J['hipB'][1] + J['hip'][1] - J['hip'][1]
    # 1) 기준 자세 재현 검사
    c = Image.new('RGBA', (W, H), (255, 255, 255, 255)); pose(c, base_angles(), J['hip']); c.convert('RGB').save(outd / 'base_rebuild.png')
    # 2) 키 자세 6장
    keys, bob = run_keys(kpall)
    hip0 = J['hip'][1] + (J['ankB'][1] - J['hipB'][1])   # 골반 높이 0 이 발목 높이가 되도록
    frames = []
    for t in np.arange(0, 1, 1 / 60):
        A, b = interp(keys, bob, t)
        c = Image.new('RGBA', (W + 700, H), (255, 255, 255, 255))
        pose(c, A, np.array([J['hip'][0] + 350, ground_base - b - (J['hipB'][1] - J['hip'][1])]))
        frames.append(c.convert('RGB'))
    for i in range(6): frames[i * 10].save(outd / f'key{i}.png')
    import pickle; pickle.dump([np.asarray(f) for f in frames], open(outd / 'frames.pkl', 'wb'))
    print('키 자세', len(keys), '골반 높이', [round(x) for x in bob])
