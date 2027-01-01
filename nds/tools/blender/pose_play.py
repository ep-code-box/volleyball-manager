"""숫자로 적은 주요 자세(원화에서 잰 각도)를 VRoid 뼈에 입히고 사이를 잇는다. toon.py 의 job "poses" 로 부른다.

자세 파일(json): {"fps", "jump":[뜨는 시각, 닿는 시각, 높이 m], "run":[[시각, 앞으로 가는 속도 m/s], …], "whip":[[시각, 머리카락이 튀어 오르는 각도], …](없어도 됨), "keys":[{"t", "name", …}]}
각도 규칙: 0 = 아래, 90 = 앞, 180 = 위, 음수 = 뒤 (화면에서 잰 각도 그대로). 몸통·머리는 앞으로 숙인 각도.
  pel 골반 / che 가슴 / head 머리 [숙임, 카메라 쪽으로 튼 각도]
  aN·aF 가까운·먼 팔 [위팔, 아래팔, 위팔 벌림, 아래팔 벌림, 손목 비틂, 손 꺾음],  lN·lF 다리 [허벅지, 정강이, 발(90=수평), 벌림]
  roll 골반·가슴이 옆으로 기운 각도 (+ = 먼 쪽이 처진다, 없으면 0)
  grip 손가락 마디마다 굽는 각도 (없으면 9, 주먹 60쯤)
"plant": true 면 땅에 있는 동안 발 앞꿈치를 첫 자세 자리에 붙이고 다리를 거기에 맞춰 굽힌다 (다리 각도는 엉덩이 높이를 정하는 데 쓴다)
키에 "feet":[가까운 발 앞, 가까운 발 옆, 먼 발 앞, 먼 발 옆], "hip":[앞, 옆, 높이] (m, 옆은 카메라 쪽이 +)를 적으면 발을 내딛는 동작: 발 자리가 바뀌는 동안 발을 든다
키에 "up":[가까운 발, 먼 발] 을 적으면 발을 그 높이(m)만큼 든다 (달리기처럼 발을 높이 드는 동작)
키에 "fk":[0~1] 을 적으면 그만큼 feet 대신 다리 각도를 그대로 쓴다 (몸을 날리거나 엎드린 자세). 이때 몸이 바닥을 뚫지 않게 들어 올린다
"track": true 면 카메라가 엉덩이를 앞뒤로 따라가고, 움직인 양(px)을 meta.json 셋째·넷째 칸에 적는다. 키의 "slide": true 는 그 키까지 발을 들지 않고 미끄러뜨린다
"from": 시각 을 적으면 그 시각부터만 그린다 (되풀이 동작의 첫 바퀴는 머리카락을 흔들어 두는 데만 쓴다)
job 의 "bones": true 면 그림 대신 뼈 움직임을 bones.json 으로 적는다 (PC 판 실시간 3D 모델용, tools/mk3d_pc.py)
"spin": [[시각, 도], …] 를 적으면 바닥에 있는 몸을 통째로 옆으로 놓인 축 둘레로 굴린다 (롤링 디그, 뒤로 넘어가면 −). "slew": 그동안 몸을 위에서 볼 때 돌린 각도
"tilt": [[시각, 도], …] 구르는 동안 몸을 통째로 옆으로 기울인 각도 (− = 오른쪽 어깨 쪽). 클수록 물구나무처럼 솟지 않고 어깨로 비스듬히 넘는다
"bob": [키마다 골반 높이(m)] 을 적으면 발이 땅에서 떨어지는 되풀이 동작(달리기): 골반이 그 높이를 따르고 발은 바닥을 뚫지 않는다
"toes": true 면 몸을 날리거나 일어나는 동안("fk" 가 0 보다 클 때) 바닥에 묻히는 발을 무릎을 굽혀 올린다
"clasp": false 면 주먹을 쥐어도 두 손을 모으지 않는다
"""
import json, math, os
from mathutils import Matrix, Quaternion, Vector

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
rad = math.radians
FIELDS = {"pel": 2, "che": 2, "head": 2, "aN": 6, "aF": 6, "lN": 4, "lF": 4, "grip": 1, "roll": 2, "sway": 1}


def direction(a, lat, side):
    """화면 각도 a, 몸 바깥으로 벌린 각도 lat. 앞 = -Y, 가까운 쪽(오른팔) = -X"""
    return Vector((side * math.sin(rad(lat)), -math.sin(rad(a)) * math.cos(rad(lat)), -math.cos(rad(a)) * math.cos(rad(lat))))


def pchip(ts, vs, t):
    """넘치지 않는 부드러운 보간"""
    if t <= ts[0]: return vs[0]
    if t >= ts[-1]: return vs[-1]
    n = len(ts); h = [ts[i + 1] - ts[i] for i in range(n - 1)]; d = [(vs[i + 1] - vs[i]) / h[i] for i in range(n - 1)]
    m = [0.0] * n
    for i in range(1, n - 1):
        if d[i - 1] * d[i] > 0:
            a, b = 2 * h[i] + h[i - 1], h[i] + 2 * h[i - 1]; m[i] = (a + b) / (a / d[i - 1] + b / d[i])
    i = max(k for k in range(n - 1) if ts[k] <= t); s = (t - ts[i]) / h[i]
    return ((1 + 2 * s) * (1 - s) ** 2 * vs[i] + s * (1 - s) ** 2 * h[i] * m[i] + s * s * (3 - 2 * s) * vs[i + 1] + s * s * (s - 1) * h[i] * m[i + 1])


def sample(keys, t):
    ts = [k["t"] for k in keys]
    return {f: [pchip(ts, [k[f][c] for k in keys], t) for c in range(n)] for f, n in list(FIELDS.items()) + ([("feet", 4), ("hip", 3), ("fk", 1), ("up", 2)] if "feet" in keys[0] else [])}


def frame(d, n):
    d = d.normalized(); n = (n - d * n.dot(d)).normalized()
    return Matrix((d, n, d.cross(n))).transposed()


class Rig:
    def __init__(self, arm):
        self.arm = arm; mw = arm.matrix_world
        self.b = {b.name: b for b in arm.data.bones}
        self.head = {n: mw @ b.head_local for n, b in self.b.items()}
        self.rot = {n: (mw @ b.matrix_local).to_quaternion() for n, b in self.b.items()}
        self.order = [b.name for b in arm.data.bones]      # 부모가 먼저 온다
        self.order.sort(key=lambda n: len(self.b[n].parent_recursive))
        self.base = arm.location.copy()
        self.chains = []
        for s in ("01", "02", "03"):
            c = [n for k in range(1, 9) for n in [f"J_Sec_Hair{k}_{s}"] if n in self.b]
            if c: self.chains.append(c)

    def deltas(self, p):
        D = {}
        J = lambda n: "J_Bip_" + n
        body = lambda v: Quaternion(Z, -rad(v[1])) @ Quaternion(X, rad(v[0]))
        pel, che, hd = body(p["pel"]), body(p["che"]), body(p["head"])
        if any(p["roll"]): pel, che = Quaternion(Y, rad(p["roll"][0])) @ pel, Quaternion(Y, rad(p["roll"][1])) @ che
        D[J("C_Hips")] = pel; D[J("C_Spine")] = pel.slerp(che, 0.35); D[J("C_Chest")] = pel.slerp(che, 0.75); D[J("C_UpperChest")] = che
        D[J("C_Neck")] = che.slerp(hd, 0.5); D[J("C_Head")] = hd
        for s, side, a, l in (("R", -1, p["aN"], p["lN"]), ("L", 1, p["aF"], p["lF"])):
            yaw = Quaternion(Z, -rad(p["pel"][1]))
            for nm, ang in (("UpperLeg", l[0]), ("LowerLeg", l[1])):
                D[J(f"{s}_{nm}")] = yaw @ Quaternion(Y, -side * rad(l[3])) @ Quaternion(X, -rad(ang))
            ft = yaw @ Quaternion(X, -rad(l[2] - 90)); D[J(f"{s}_Foot")] = ft; D[J(f"{s}_ToeBase")] = ft
            du, dl = direction(a[0], a[2], side), direction(a[1], a[3], side)
            n = du.cross(dl) + Vector((-0.06, 0, 0)); d0 = Vector((side, 0, 0)); n0 = Vector((0, 0, -side))
            F0 = frame(d0, n0).transposed()
            up = (frame(du, n) @ F0).to_quaternion(); lo = (frame(dl, n) @ F0).to_quaternion()
            rel = (che @ d0).rotation_difference(du); ax, an = rel.to_axis_angle()
            D[J(f"{s}_Shoulder")] = Quaternion(ax, min(an, math.pi) * 0.2) @ che
            D[J(f"{s}_UpperArm")] = up
            D[J(f"{s}_LowerArm")] = Quaternion(dl, rad(a[4]) * 0.5) @ lo
            hand = Quaternion(dl, rad(a[4])) @ lo
            hand = hand @ Quaternion(Y, side * rad(a[5])); D[J(f"{s}_Hand")] = hand
            fist = max(0.0, min(1.0, (p["grip"][0] - 25) / 30))                # 주먹 쥘 때 엄지를 손가락 옆으로 눕힌다
            for k in (1, 2, 3) if fist else (): D[J(f"{s}_Thumb{k}")] = hand @ Quaternion(Z, side * rad(38 + 8 * k) * fist) @ Quaternion(Y, side * rad(14 * k) * fist)
            for f in ("Index", "Middle", "Ring", "Little"):
                spread = {"Index": 1, "Middle": 0.3, "Ring": -0.4, "Little": -1.1}[f] * 7
                for k in (1, 2, 3): D[J(f"{s}_{f}{k}")] = hand @ Quaternion(Z, -side * rad(spread)) @ Quaternion(Y, side * rad(p["grip"][0] * k))
        return D

    def solve(self, D):
        """각 뼈의 월드 회전 차이와 관절 위치"""
        R, H = {}, {}
        for n in self.order:
            par = self.b[n].parent
            pr, ph, p0 = (R[par.name], H[par.name], self.head[par.name]) if par else (Quaternion(), self.head[n], self.head[n])
            H[n] = ph + pr @ (self.head[n] - p0); R[n] = D.get(n, pr)
        return R, H

    def apply(self, R, offset):
        for n in self.order:
            pb = self.arm.pose.bones[n]; par = self.b[n].parent; q0 = self.rot[n]
            pr = R[par.name] if par else Quaternion()
            pb.rotation_mode = "QUATERNION"; pb.location = (0, 0, 0); pb.scale = (1, 1, 1)
            pb.rotation_quaternion = q0.inverted() @ pr.inverted() @ R[n] @ q0
        self.arm.location = self.base + offset


class Hair:
    """포니테일: 마디마다 '아래에서 뒤로 들린 각도'를 감쇠 스프링으로 흔든다.
    바람·낙하 속도가 정한 각도를 뿌리부터 끝까지 늦게 따라가 물결이 전해진다. 등보다 앞으로는 못 간다 (부딪혀 튕기는 계산이 없어 떨지 않는다)"""

    def __init__(self, rig, R, H, off):
        self.rig = rig; self.rest = []; self.a = []; self.v = []
        for c in rig.chains:
            pts = [rig.head[n] for n in c]; pts.append(pts[-1] + (pts[-1] - pts[-2]))
            self.rest.append([(pts[i + 1] - pts[i]).normalized() for i in range(len(c))]); self.a.append([40.0] * len(c)); self.v.append([0.0] * len(c))

    def step(self, R, H, off, dt, wind):
        rig = self.rig; qh = R["J_Bip_C_Head"]; out = {}
        back = 0.8 + 1.7 * max(0.0, wind.y); down = 9.8 + 3.0 * max(-3.2, min(2.0, wind.z / 0.75))          # 떨어질 때는 바람이 밀어 올린다
        goal = math.degrees(math.atan2(back, max(down, 0.6))) + wind.x          # x = 몸을 채찍처럼 접을 때 튀어 오르는 각도
        spine = H["J_Bip_C_Neck"] - H["J_Bip_C_Hips"]; lean = math.degrees(math.atan2(-spine.y, spine.z))      # 등이 누운 각도
        for ci, c in enumerate(rig.chains):
            A, V, L = self.a[ci], self.v[ci], self.rest[ci]; n = len(c)
            for i in range(n):
                r = qh @ L[i]; own = math.degrees(math.atan2(r.y, -r.z))
                g = goal + (ci - 1) * 5 * i / n + 10 * math.sin(i / n * math.pi * 1.5)                                 # 가닥은 끝에서 조금 벌어지고 S 자로 휜다
                tgt = 0.55 * own + 0.45 * g if i == 0 else 0.6 * A[i - 1] + 0.4 * g
                w = 17 - 6 * i / n; V[i] += (w * w * (tgt - A[i]) - 2 * 0.62 * w * V[i]) * dt; A[i] += V[i] * dt
                lo = lean + 3 + 5 * min(i, 2)
                if i and A[i] < lo: A[i] = lo; V[i] = max(V[i], 0.0)
            for i, nm in enumerate(c):
                d = Vector((L[i].x * 0.5, math.sin(rad(A[i])), -math.cos(rad(A[i])))).normalized(); out[nm] = (qh @ L[i]).rotation_difference(d) @ qh
        return out


def run(arm, job, shoot, OUT):
    S = json.load(open(job["poses"])); S["fps"] = job.get("fps") or S["fps"]; keys = S["keys"]; rig = Rig(arm)
    for k in keys: k.setdefault("grip", [9]); k.setdefault("fk", [0]); k.setdefault("up", [0, 0]); k.setdefault("roll", [0, 0]); k.setdefault("sway", [0])
    t0, t1, height = S["jump"]; runs = S["run"]

    walk = "feet" in keys[0]; plant = S.get("plant") or walk; shoot.fixed = (0.0, 0.0) if plant else None; B = lambda n: "J_Bip_" + n

    def ball(H, s): return H[B(f"{s}_ToeBase")]

    def toe_yaw(p, side): return Quaternion(Z, -rad(p["pel"][1] - side * 5))             # 발끝은 골반보다 조금 바깥

    def clasp(D, p):
        """주먹을 쥘수록(grip) 두 팔을 어깨에서 돌려 양손을 한곳에 모은다"""
        w = max(0.0, min(1.0, (p["grip"][0] - 20) / 30))
        if not w or not S.get("clasp", True): return
        R, H = rig.solve(D); M = (H[B("R_Hand")] + H[B("L_Hand")]) / 2
        for s, side in (("R", -1), ("L", 1)):
            o = H[B(f"{s}_UpperArm")]; q = Quaternion().slerp((H[B(f"{s}_Hand")] - o).rotation_difference(M + Vector((side * 0.022, 0, 0)) - o), w)
            for n in D:
                if n.startswith(B(s + "_")) and any(k in n for k in ("UpperArm", "LowerArm", "Hand", "Index", "Middle", "Ring", "Little", "Thumb")): D[n] = q @ D[n]

    FLOOR = [("C_Hips", 0.10), ("C_UpperChest", 0.11), *((f"{s}_{n}", r) for s in "LR" for n, r in (("LowerLeg", 0.05), ("Foot", 0.05), ("ToeBase", 0.035), ("LowerArm", 0.035), ("Hand", 0.025), ("Middle3", 0.012)))]

    SOLE = [("Foot", 0.06), ("ToeBase", 0.02), ("ToeBase", -0.07)]

    def toes_up(D, z):
        """몸을 날리거나 일어나는 동안 신발이 바닥에 묻히면 몸을 들지 않고 그 다리만 더 굽힌다 (미는 발이 11cm 묻히던 것, 2026-12-31)"""
        for _ in range(4):
            R, H = rig.solve(D); deep = 0.0
            for s in "LR":
                d = min((H[B(f"{s}_{n}")] + R[B(f"{s}_{n}")] @ Vector((0, dy, -rig.head[B(f"{s}_{n}")].z))).z for n, dy in SOLE) + z
                if d > -0.002: continue
                deep = min(deep, d); h, k0, a0 = (H[B(f"{s}_{n}")] for n in ("UpperLeg", "LowerLeg", "Foot")); a, b = (k0 - h).length, (a0 - k0).length
                v = a0 + Vector((0, 0, -d)) - h; L = max(abs(a - b) + 0.01, min(v.length, (a + b) * 0.999)); u = v.normalized(); f = k0 - h; f = f - u * f.dot(u)      # 무릎은 지금 굽은 쪽으로
                if f.length < 1e-4: f = R[B(f"{s}_UpperLeg")] @ Vector((0, -1, 0)); f = f - u * f.dot(u)
                c = max(-1, min(1, (a * a + L * L - b * b) / (2 * a * L))); k1 = h + u * (a * c) + f.normalized() * (a * math.sqrt(1 - c * c)); a1 = h + u * L
                D[B(f"{s}_UpperLeg")] = (k0 - h).rotation_difference(k1 - h) @ D[B(f"{s}_UpperLeg")]; D[B(f"{s}_LowerLeg")] = (a0 - k0).rotation_difference(a1 - k1) @ D[B(f"{s}_LowerLeg")]
            if deep > -0.002: return

    def planted(t):
        """발을 붙인 자세: 앞꿈치 자리를 지키도록 무릎을 다시 구한다 (옆으로 벌린 다리 포함). 공중에서는 적힌 각도 그대로"""
        p = sample(keys, t); D = rig.deltas(p); air = t0 < t < t1
        free = min(1.0, min(t - t0, t1 - t) / 0.08) if air else 0.0                      # 발끝: 땅에서는 바닥에 평평, 뜨면 발을 따라간다
        for s, side, l in (("R", -1, p["lN"]), ("L", 1, p["lF"])):
            y = toe_yaw(p, side); D[B(f"{s}_Foot")] = ft = y @ Quaternion(X, -rad(l[2] - 90))
            D[B(f"{s}_ToeBase")] = y.slerp(ft, free) if l[2] < 90 else ft
        clasp(D, p); R, H = rig.solve(D); low = min(ball(H, s).z - rig.head[B(f"{s}_ToeBase")].z for s in "LR")
        if air: return R, H, low, None
        mid = (ball(H, "L") + ball(H, "R")) / 2; a0 = anchor[0 if t <= t0 else 1]
        if walk:                                                                        # 엉덩이와 발 자리를 직접 정한 동작
            hp, hr = p["hip"], rig.head[B("C_Hips")]; off = Vector((-hp[1], -hp[0], hp[2])) - hr; low = -off.z; mid = Vector((-off.x, -off.y, 0)); a0 = {}
            i = max([j for j in range(len(keys) - 1) if keys[j]["t"] <= t] or [0]); u = min(1.0, max(0.0, (t - keys[i]["t"]) / (keys[i + 1]["t"] - keys[i]["t"])))
            for s, c in (("R", 0), ("L", 2)):
                go = math.dist(keys[i]["feet"][c:c + 2], keys[i + 1]["feet"][c:c + 2]); a0[s] = Vector((-p["feet"][c + 1], -p["feet"][c], p["up"][c // 2] + (0 if keys[i + 1].get("slide") or any(keys[i]["up"] + keys[i + 1]["up"]) else min(0.09, go * 0.3)) * 4 * u * (1 - u)))
        for s, side, l in (("R", -1, p["lN"]), ("L", 1, p["lF"])):
            foot, toe, up, kn = (rig.head[B(f"{s}_{n}")] for n in ("Foot", "ToeBase", "UpperLeg", "LowerLeg"))
            goal = Vector((mid.x + a0[s].x, mid.y + a0[s].y, low + toe.z + (a0[s].z if walk else 0))); an = goal - D[B(f"{s}_Foot")] @ (toe - foot); h = H[B(f"{s}_UpperLeg")]
            y = toe_yaw(p, side); v = an - h; a, b = (kn - up).length, (foot - kn).length; d = min(v.length, (a + b) * 0.999); u = v.normalized()
            f = y @ Vector((side * 0.2, -1, 0)); f = (f - u * f.dot(u)).normalized(); c = max(-1, min(1, (a * a + d * d - b * b) / (2 * a * d)))       # 무릎은 발끝 쪽으로 굽는다
            knee = h + u * (a * c) + f * (a * math.sqrt(1 - c * c)); end = h + u * d
            for nm, r0, to in (("UpperLeg", kn - up, knee - h), ("LowerLeg", foot - kn, end - knee)): q = (y @ r0).rotation_difference(to) @ y; D[B(f"{s}_{nm}")] = q.slerp(D[B(f"{s}_{nm}")], p["fk"][0]) if walk else q
        if walk and p["fk"][0] > 0 and S.get("toes"): toes_up(D, off.z)
        R, H = rig.solve(D)
        if walk and (p["fk"][0] > 0 or "slew" in S):                                     # 엎드린 몸: 바닥보다 내려간 만큼 들어 올린다
            sp = pchip([a for a, _ in S["spin"]], [b for _, b in S["spin"]], t) if "spin" in S else 0
            if sp or "slew" in S:                                                       # 통째로 굴린다: 관절 각도는 그대로, 골반을 지나는 축으로만
                c = H[B("C_Hips")].copy(); q = Quaternion(Z, rad(pchip([a for a, _ in S["slew"]], [b for _, b in S["slew"]], t))) @ Quaternion(X, rad(sp)) @ Quaternion(Y, rad(pchip([a for a, _ in S["tilt"]], [b for _, b in S["tilt"]], t) if "tilt" in S else 0))
                up_ = {b.name for b in rig.b[B("C_Hips")].parent_recursive}; R = {n: r if n in up_ else q @ r for n, r in R.items()}; H = {n: h if n in up_ else c + q @ (h - c) for n, h in H.items()}
            low += min(0.0, min(H[B(n)].z - low - r for n, r in FLOOR + ([("C_Head", 0.09), ("L_UpperArm", 0.06), ("R_UpperArm", 0.06), ("L_LowerLeg", 0.06)] if "spin" in S else []))) * p["fk"][0]
        return R, H, low, mid

    anchor = [None, None]
    if plant:
        for i, k in enumerate((keys[0], keys[-1])):
            p = sample(keys, k["t"]); H = rig.solve(rig.deltas(p))[1]; m = (ball(H, "L") + ball(H, "R")) / 2; anchor[i] = {s: ball(H, s) - m for s in "LR"}

    def shift(t):
        """몸을 앞뒤로 옮기는 양: 땅에서는 두 발 가운데가 제자리, 공중에서는 엉덩이가 곧게 나아간다"""
        if not plant: return Vector()
        if t <= t0 or t >= t1: return -planted(t)[3]
        u = (t - t0) / (t1 - t0); return -(planted(t0)[3] * (1 - u) + planted(t1)[3] * u)

    def pose(t):
        if plant: return planted(t)[:3]
        R, H = rig.solve(rig.deltas(sample(keys, t)))
        low = min(min((H[f"J_Bip_{s}_{b}"] + R[f"J_Bip_{s}_Foot"] @ (Vector((0, dy, 0)) + Vector((0, 0, -rig.head[f"J_Bip_{s}_{b}"].z)))).z for b, dy in (("Foot", 0.06), ("ToeBase", -0.07))) for s in "LR")
        return R, H, low

    g0, g1 = pose(t0)[2], pose(t1)[2]

    def lift(t, low):
        if t <= t0 or t >= t1: return -low
        u = (t - t0) / (t1 - t0); return -(g0 + (g1 - g0) * u) + 4 * height * u * (1 - u)   # 몸(엉덩이)이 포물선을 그린다

    if S.get("bob"):                                                                     # 달리기: 두 발이 다 뜨는 때가 있어 골반 높이를 따로 정한다
        bt = [k["t"] for k in keys]; bob = lambda t: pchip(bt, S["bob"], t)

        def raw(t):
            R, H = rig.solve(rig.deltas(sample(keys, t)))
            return R, H, min((H[B(f"{s_}_{b}")] + R[B(f"{s_}_{b}")] @ Vector((0, dy, -rig.head[B(f"{s_}_{b}")].z))).z for s_ in "LR" for b, dy in (("Foot", 0.06), ("ToeBase", -0.05)))
        base = -min(raw(S["from"] * (1 + i / 48))[2] + bob(S["from"] * (1 + i / 48)) for i in range(48))      # 한 바퀴에서 가장 낮은 발이 바닥에 닿는 높이

        def pose(t):
            R, H, foot = raw(t); return R, H, -max(base + bob(t), -foot)
        def shift(t): return Vector((-sample(keys, t)["sway"][0], 0, 0))
        g0 = g1 = 0; shoot.fixed = (0.0, 0.0); print("CLEAR", *(f"{base + bob(S['from'] + S['from'] * i / 18) + raw(S['from'] + S['from'] * i / 18)[2]:.3f}" for i in range(18)))
    elif not plant and S.get("track"):
        shoot.fixed = (0.0, 0.0)
        def shift(t): return Vector((-sample(keys, t)["sway"][0], 0, 0))

    W = S.get("whip") or [[0, 0], [1, 0]]; whip = lambda t: pchip([a for a, _ in W], [b for _, b in W], t)
    speed = lambda t: pchip([a for a, _ in runs], [b for _, b in runs], t)
    dt = 1 / 240; t = keys[0]["t"]; x = -speed(t) * 0
    R, H, low = pose(t); hair = Hair(rig, R, H, Vector((0, 0, lift(t, low))))
    for k in range(360):                                       # 처음 머리 모양을 달리는 바람에 맞춰 가라앉힌다
        D = hair.step(R, H, Vector((0, 0, lift(t, low))), dt, Vector((0, speed(t), 0)))
    shots = [(k["t"], k["name"]) for k in keys] if job.get("keys_only") else \
        [(keys[0]["t"] + i / S["fps"], f"{i:02d}") for i in range(int((keys[-1]["t"] - keys[0]["t"]) * S["fps"] + 1.5))]
    if "from" in S: shots = [q for q in shots if q[0] >= S["from"] - 1e-6]         # 되풀이 동작: 머리카락이 자리 잡은 둘째 바퀴만 그린다
    meta = []; last = lift(t, low); bones = []
    for i, (ts, nm) in enumerate(shots):
        while t < ts - 1e-6:
            t = min(t + dt, ts); R, H, low = pose(t); off = Vector((0, 0, lift(t, low)))
            vz = (off.z - last) / dt; last = off.z
            D = hair.step(R, H, off, dt, Vector((whip(t), speed(t), vz * 0.75)))     # 몸은 제자리, 대신 앞바람을 준다
        R, H, low = pose(ts); g = shift(ts); off = Vector((g.x, g.y, lift(ts, low)))
        for c in rig.chains:
            for n in c: R[n] = D[n]
        rig.apply(R, off)
        if S.get("track") and walk: shoot.fixed = (0.0, -sample(keys, ts)["hip"][0] or 1e-9)
        if job.get("bones"):
            hp = H[B("C_Hips")] + off; at = shoot.fixed or (hp.x, hp.y); up = 4 * height * max(0.0, (ts - t0) / (t1 - t0) * (1 - (ts - t0) / (t1 - t0)))
            loc = {n: (R[rig.b[n].parent.name] if rig.b[n].parent else Quaternion()).inverted() @ R[n] for n in rig.order}
            bones.append([ts, up, [hp.x - at[0], hp.y - at[1], hp.z], {n: [round(v, 5) for v in q] for n, q in loc.items() if abs(q.w) < 0.999999}])
            continue
        if job.get("preview_frames") is not None and nm not in job["preview_frames"]:
            continue
        shoot(os.path.join(OUT, f"{i:02d}_{nm}.png" if job.get("keys_only") else f"f{nm}.png"), 0.0); meta.append([ts, off.z, *shoot.px, shoot.marks, 4 * height * max(0.0, (ts - t0) / (t1 - t0) * (1 - (ts - t0) / (t1 - t0)))])
        if plant or S.get("track"): print("FEET", nm, *(f"{(H[B(s + chr(95) + "ToeBase")] + off).x:.3f},{(H[B(s + chr(95) + "ToeBase")] + off).y:.3f},{(H[B(s + chr(95) + "ToeBase")] + off).z:.3f}" for s in "LR"))
    if job.get("bones"): json.dump(bones, open(os.path.join(OUT, "bones.json"), "w")); return
    json.dump(meta, open(os.path.join(OUT, "meta.json"), "w"))
    print("RENDERED", len(meta))
