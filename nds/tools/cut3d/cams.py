# 컷신 네 가지의 카메라와 공 자리. 카메라 = (진행, 자리, 보는 곳, 렌즈 mm, 기울기). 앞 = -y, 때리는 팔 쪽 = -x
def _v(a, b, c): return Vector((a, b, c))
def spikeA(t, h, bone):     # 낮은 옆자리에서 올려다본다: 떠오르며 활처럼 휜다
    u = ease((t + .40) / .30); c = bone("C_Chest")
    return u, _v(-2.35 + .5 * u, h.y + .55 - .7 * u, .55 + .5 * u), _v(.05, c.y - .26 + .22 * u, c.z - .06 - .06 * u), 33 + 3 * u, 9 - 16 * u
def spikeB(t, h, bone):     # 아래에서 비스듬히 마주 본다
    u = ease((t + .09) / .12); c = bone("C_Chest"); hd = bone("C_Head")
    return u, _v(-1.05 + .15 * u, h.y - 1.75 + .15 * u, h.z + .02), _v(.02, c.y - .10, hd.z + .13), 37, -16 + 6 * u
def serveA(t, h, bone):     # 앞에서 올려다본다: 이쪽으로 날아온다
    u = ease((t + .45) / .32); c = bone("C_Chest")
    return u, _v(-1.75 + .3 * u, h.y - 2.0 + .1 * u, .35 + .25 * u), _v(.04, c.y, c.z - .02 - .08 * u), 32 + 3 * u, -12 + 20 * u
def serveB(t, h, bone):     # 옆모습: 끝까지 뻗은 팔
    u = ease((t + .09) / .12); c = bone("C_Chest"); hd = bone("C_Head")
    return u, _v(-2.25, h.y - .75 + .1 * u, h.z - .45), _v(0, c.y - .32, hd.z + .06), 40, 12 - 5 * u
def digA(t, h, bone):       # 바닥 가까이에서: 옆으로 몸을 날린다
    u = ease((t + .34) / .28); c = bone("C_Chest")
    return u, _v(-2.35, h.y - 1.05 - .15 * u, .30 - .06 * u), _v(0, c.y - .06, .62 - .14 * u), 35, 8 - 14 * u
def digB(t, h, bone):       # 손끝 앞에서
    u = ease((t + .12) / .1); c = bone("C_Chest"); hd = bone("C_Head")
    return u, _v(-1.75, h.y - 2.15, .24), _v(-.02, hd.y - .18, hd.z + .12), 37, 9 - 5 * u
def blockA(t, h, bone):     # 상대 발밑에서 올려다본다: 벽처럼 솟는다
    u = ease((t + .32) / .28); c = bone("C_Chest")
    return u, _v(-1.15 + .3 * u, h.y - 2.35, .40), _v(0, c.y, c.z + .10 + .12 * u), 31, 12 - 18 * u
def blockB(t, h, bone):     # 두 손과 공
    u = ease((t + .1) / .1); hd = bone("C_Head")
    return u, _v(-.85 + .1 * u, h.y - 1.95, h.z + .10), _v(0, h.y - .05, hd.z + .20), 33, -10 + 5 * u
def eye(t, h, bone):        # 얼굴만 가득 (가로 띠로 잘라 쓴다)
    u = (t + .20) / .1; hd = bone("C_Head"); f = _v(-.34, -.94, .12).normalized()
    return u, hd + _v(0, 0, .06) + f * (.62 - .05 * u), hd + _v(0, -.02, .055), 70, -8
def card(t, h, bone):       # 마무리: 상반신
    hd = bone("C_Head"); a = math.radians(job.get("fyaw", 22)); d = 2.3
    return 0, _v(hd.x - d * math.sin(a), hd.y - d * math.cos(a), hd.z - .35), _v(hd.x, hd.y, hd.z - .155), 84, job.get("froll", -5)
CAMS = dict(spikeA=spikeA, spikeB=spikeB, serveA=serveA, serveB=serveB, digA=digA, digB=digB, blockA=blockA, blockB=blockB, eye=eye, card=card)
def ball_at(kind, t, hit, bone):      # 맞는 순간 손 앞, 그 전에는 날아온 쪽
    r = bone("R_Middle1"); k = max(0, hit - t)
    if kind == "dig": return _v(r.x + .02, r.y - .10 - 5.0 * k, r.z + .10 + 3.2 * k)
    if kind == "block": l = bone("L_Middle1"); return _v((r.x + l.x) / 2, min(r.y, l.y) - .13 - 7.0 * k, (r.z + l.z) / 2 - .02 + .6 * k)
    return _v(r.x, r.y - .10 - .25 * k, r.z + .02 + 1.6 * k)
