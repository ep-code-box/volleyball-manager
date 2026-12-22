#!/usr/bin/env python3
"""효과음을 식으로 합성한다 (녹음·남의 음원 없음).  python3 tools/mksound.py
→ ../assets/sound/snd.bin (PC: 32kHz 16비트), nitrofs/snd/snd.bin (NDS: 16kHz IMA-ADPCM), source/sound_data.h (번호), art/sound/*.wav (들어 보기)
"""
import struct, wave
from pathlib import Path
import numpy as np
from scipy.signal import butter, sosfilt, resample_poly
ROOT = Path(__file__).resolve().parents[1]; SR = 32000; R = np.random.default_rng(7)
def T(d): return np.arange(int(d * SR)) / SR
def noise(d): return R.standard_normal(int(d * SR))
def bp(x, lo, hi, o=2): return sosfilt(butter(o, [lo, hi], "band", fs=SR, output="sos"), x)
def lp(x, f, o=2): return sosfilt(butter(o, f, "low", fs=SR, output="sos"), x)
def hp(x, f, o=2): return sosfilt(butter(o, f, "high", fs=SR, output="sos"), x)
def env(d, a, tau): t = T(d); return np.minimum(t / max(a, 1e-5), 1) * np.exp(-np.maximum(t - a, 0) / tau)
def drop(d, f0, f1, tau, a=.001, dec=.06): t = T(d); f = f1 + (f0 - f1) * np.exp(-t / tau); return np.sin(2 * np.pi * np.cumsum(f) / SR) * env(d, a, dec)
def mix(d, *L):
    o = np.zeros(int(d * SR))
    for at, x in L: i = int(at * SR); n = min(len(x), len(o) - i); o[i:i + n] += x[:n]
    return o
def room(x, wet=.25, size=1.0, d=.5):      # 체육관 울림: 짧은 반사 여럿 + 잦아드는 잡음
    n = int(d * SR); ir = np.zeros(n); ir[0] = 1
    for k in range(14): ir[int(SR * size * R.uniform(.011, .09))] += R.choice([-1, 1]) * wet * .5 * np.exp(-k * .12)
    t = np.arange(n) / SR; ir += lp(R.standard_normal(n), 3800) * np.exp(-t / (d * .22)) * wet * .09; return np.convolve(x, ir)[:len(x) + n]
def norm(x, p=.9): f = np.minimum(1, np.arange(len(x))[::-1] / 200); return x * f / (np.abs(x).max() + 1e-9) * p
S = {}
# ── 공: 가죽 공은 '딱' 하는 접촉 잡음 + 공 속 공기가 울리는 낮은 소리
def ball(d, crack, body, f0, f1, dec, hi=5200, w=.2): return room(mix(d, (0, bp(noise(d), 900, hi) * env(d, .0006, .009) * crack), (0, drop(d, f0, f1, .018, .001, dec) * body), (0, bp(noise(d), 180, 700) * env(d, .001, .03) * body * .5)), w)
S["SPIKE"] = norm(np.tanh(ball(.34, 1.5, 1.7, 420, 120, .075, 7500, .34) * 1.8), .98)
S["HIT"] = norm(ball(.26, .9, 1.2, 360, 150, .05, 5200, .26), .82)
S["SERVE"] = norm(np.tanh(ball(.32, 1.2, 1.5, 390, 130, .065, 6500, .36) * 1.5), .92)
S["PASS"] = norm(ball(.24, .45, 1.2, 270, 145, .05, 2600, .22), .74)       # 팔뚝: 둔탁
S["SET"] = norm(ball(.16, .35, .55, 520, 330, .022, 4200, .16), .42)          # 손끝: 가볍고 짧게
S["BLOCK"] = norm(np.tanh(mix(.4, (0, ball(.3, 1.3, 1.4, 380, 125, .06, 6500, .3)), (.028, ball(.25, .9, .9, 300, 140, .05, 4200, .2))) * 1.5), .95)
S["BOUNCE"] = norm(ball(.3, .5, 1.5, 210, 92, .07, 2200, .3), .8)
S["NETBALL"] = norm(room(bp(noise(.22), 300, 2600) * env(.22, .02, .05), .2), .4)
# ── 신발: 고무가 마루에 끌리는 소리 (불안정한 떨림)
def squeak(d, f, seed):
    r = np.random.default_rng(seed); t = T(d); w = f * (1 + .10 * np.sin(2 * np.pi * r.uniform(9, 16) * t) + .16 * t / d); ph = 2 * np.pi * np.cumsum(w) / SR
    return (np.sign(np.sin(ph)) * .4 + np.sin(2 * ph) * .5) * (.6 + .4 * np.sin(2 * np.pi * 73 * t)) * np.sin(np.pi * np.minimum(t / d, 1)) ** .7
S["SQUEAK1"] = norm(room(lp(squeak(.11, 1750, 1), 5200), .3), .34); S["SQUEAK2"] = norm(room(lp(squeak(.075, 2250, 5), 6000), .3), .28)
S["SLIDE"] = norm(room(mix(.5, (0, bp(noise(.5), 350, 2400) * env(.5, .03, .14)), (0, drop(.25, 130, 60, .03, .002, .06) * 1.6), (.05, lp(squeak(.16, 1300, 9), 3500) * .25)), .25), .7)
S["LAND"] = norm(room(drop(.16, 120, 58, .02, .001, .04) + bp(noise(.16), 200, 1400) * env(.16, .001, .02) * .5, .2), .42)
# ── 호루라기: 구슬이 굴러 음이 떨린다
def whistle(d):
    t = T(d); a = np.minimum(t / .012, 1) * np.minimum((d - t) / .03, 1); trill = .5 + .5 * np.sin(2 * np.pi * 34 * t); f = 2950 + 170 * trill; ph = 2 * np.pi * np.cumsum(f) / SR
    return (np.sin(ph) + .35 * np.sin(ph * 1.031) + .15 * np.sin(2 * ph) + bp(noise(d), 2300, 5200) * .13) * a * (.62 + .38 * trill)
S["WHISTLE"] = norm(room(whistle(.42), .4, 1.6, .7), .55); S["WHISTLE2"] = norm(room(mix(1.05, (0, whistle(.16)), (.24, whistle(.75))), .4, 1.6, .7), .58)
def buzzer(d): t = T(d); return np.tanh(sum(np.sign(np.sin(2 * np.pi * f * t)) for f in (233, 236.5, 466)) * .5) * np.minimum(t / .01, 1) * np.minimum((d - t) / .04, 1)
S["BUZZER"] = norm(room(lp(buzzer(.9), 3200), .4, 1.8, .7), .5)
# ── 관중: 목소리 여럿을 모음(포먼트)으로 거른 잡음 띠 + 박수
def voices(d, n, lo, hi, vow, seed, rise=0):
    r = np.random.default_rng(seed); t = T(d); o = np.zeros(len(t))
    for _ in range(n):
        f0 = r.uniform(lo, hi) * (1 + rise * np.minimum(t / .5, 1)) * (1 + .02 * np.sin(2 * np.pi * r.uniform(3, 7) * t + r.uniform(0, 6)) + .012 * np.interp(t, np.linspace(0, d, 12), r.standard_normal(12))); ph = 2 * np.pi * np.cumsum(f0) / SR + r.uniform(0, 6); st = r.uniform(0, .22)
        o += sum(np.sin(k * ph) / k ** .8 for k in range(1, 9)) * r.uniform(.5, 1) * np.clip((t - st) / .12, 0, 1)
    return sum(bp(o, f * .8, f * 1.25) * g for f, g in vow)
def claps(d, rate, seed):
    r = np.random.default_rng(seed); o = np.zeros(int(d * SR))
    for _ in range(int(d * rate)):
        i = int(r.uniform(0, d - .05) * SR); n = int(.03 * SR); f = r.uniform(900, 2400); o[i:i + n] += bp(r.standard_normal(n), f * .7, f * 1.4) * np.exp(-np.arange(n) / SR / .006) * r.uniform(.2, 1)
    return o
AH = ((800, 1), (1250, .7), (2600, .25)); OH = ((480, 1), (850, .7), (2400, .12))
def swell(d, a, tau): t = T(d); return np.minimum(t / a, 1) ** 1.4 * np.exp(-np.maximum(t - a - .35, 0) / tau)
d = 2.3; v = voices(d, 34, 190, 430, AH, 11, .22); c = claps(d, 150, 3)
S["CHEER"] = norm(room((v / np.abs(v).max() * .8 + bp(noise(d), 500, 3500) / 3.2 * .5 + c / np.abs(c).max() * .5) * swell(d, .16, .62), .3, 2, .5), .85)
d = 1.35; v = voices(d, 26, 150, 330, OH, 21, -.14); S["OOH"] = norm(room((v / np.abs(v).max() + bp(noise(d), 300, 1600) / 3.5 * .4) * swell(d, .13, .3), .3, 2, .4), .6)
d = 4.0; v = voices(d + .5, 30, 110, 300, ((420, 1), (900, .5), (1900, .12)), 31); c = claps(d + .5, 9, 8); a = v / np.abs(v).max() * .5 * (.8 + .2 * np.sin(2 * np.pi * .7 * T(d + .5))) + bp(noise(d + .5), 180, 1500) / 3.5 * .55 + c / np.abs(c).max() * .14
n = int(d * SR); k = int(.5 * SR); w = np.linspace(0, 1, k); loop = a[:n].copy(); loop[:k] = a[:k] * np.sqrt(w) + a[n:n + k] * np.sqrt(1 - w); S["CROWD"] = loop / np.abs(loop).max() * .55      # 끝과 처음이 이어지는 웅성거림 (되풀이)
# ── 화면 조작
def blip(f, d, tau, h=.3): t = T(d); return (np.sin(2 * np.pi * f * t) + h * np.sin(4 * np.pi * f * t) + h * .5 * np.sign(np.sin(2 * np.pi * f * t))) * env(d, .001, tau)
S["MOVE"] = norm(blip(1180, .05, .012), .26); S["OK"] = norm(mix(.16, (0, blip(880, .07, .02)), (.045, blip(1320, .11, .035))), .38); S["BACK"] = norm(mix(.14, (0, blip(700, .07, .02)), (.045, blip(470, .09, .03))), .32)
S["TEXT"] = norm(lp(blip(640, .028, .007, .2), 4000), .16); S["CARD"] = norm(mix(.45, (0, bp(noise(.12), 1500, 7000) * env(.12, .03, .03)), *((.05 + i * .055, blip(f, .22, .07)) for i, f in enumerate((660, 880, 1108)))), .42)
S["POINT"] = norm(mix(.5, *((i * .07, blip(f, .3, .10, .2)) for i, f in enumerate((784, 988, 1175)))), .36); S["LOST"] = norm(mix(.45, (0, blip(440, .2, .08, .2)), (.11, blip(349, .3, .1, .2))), .28)
# ── 컷신
def whoosh(d, f0, f1): t = T(d); u = t / d; n = noise(d); lo = lp(n, max(f0, 300)); hi_ = bp(n, f1 * .5, f1 * 1.5); return (lo * (1 - u) + hi_ * u * 1.6) * np.sin(np.pi * u) ** 1.5
S["C_JUMP"] = norm(mix(.75, (0, whoosh(.6, 400, 3800)), (0, drop(.3, 90, 170, .1, .02, .12) * .7)), .75)
S["C_SLASH"] = norm(mix(.3, (0, whoosh(.16, 1200, 6500) * 1.3), (.06, bp(noise(.2), 2500, 9000) * env(.2, .001, .03))), .6)
g = [(R.uniform(0, .42) ** 1.5, R.uniform(2200, 8800), R.uniform(.03, .16), R.uniform(.2, 1)) for _ in range(46)]
glass = mix(.95, (0, hp(noise(.2), 2400) * env(.2, .0008, .028) * 1.6), *((a, np.sin(2 * np.pi * f * T(.4)) * env(.4, .0006, q) * w) for a, f, q, w in g))
S["C_GLASS"] = norm(room(glass, .3, 1.2, .5), .72)
S["C_IMPACT"] = norm(np.tanh(mix(1.1, (0, drop(1.0, 190, 38, .06, .001, .30) * 1.8), (0, S["SPIKE"] * 1.6), (0, lp(noise(.6), 900) * env(.6, .001, .09) * .9)) * 1.6), .98)
S["C_STAMP"] = norm(mix(.22, (0, drop(.2, 170, 70, .02, .001, .05) * 1.3), (0, bp(noise(.1), 700, 4200) * env(.1, .0008, .012))), .62)
def chord(d, F, tau): t = T(d); return sum(sum(np.sin(2 * np.pi * f * k * t + k) / k for k in range(1, 7)) for f in F) * env(d, .004, tau)
S["C_NAME"] = norm(room(np.tanh(mix(1.3, (0, chord(.16, (220, 330), .06)), (.13, chord(1.1, (293.7, 440, 587.3), .32)), (.13, drop(.4, 110, 55, .04, .001, .1) * 3)) * .5), .3, 1.4, .6), .62)
NAMES = list(S)
# ── 묶기
STEP = [7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767]
IDX = [-1, -1, -1, -1, 2, 4, 6, 8]
def adpcm(x):
    x = np.clip(x * 32767, -32767, 32767).astype(int); p, i = int(x[0]), 20; o = bytearray(struct.pack("<hH", p, i)); nib = []
    for s in x[1:]:
        st = STEP[i]; df = int(s) - p; c = 8 if df < 0 else 0; df = abs(df); dq = st >> 3
        if df >= st: c |= 4; df -= st; dq += st
        if df >= st >> 1: c |= 2; df -= st >> 1; dq += st >> 1
        if df >= st >> 2: c |= 1; dq += st >> 2
        p = max(-32767, min(32767, p - dq if c & 8 else p + dq)); i = max(0, min(88, i + IDX[c & 7])); nib.append(c)
    nib += [0] * (-len(nib) % 8)
    for a, b in zip(nib[::2], nib[1::2]): o.append(a | b << 4)
    return bytes(o)
def pack(rate, enc):
    body = bytearray(); hd = bytearray(struct.pack("<II", len(NAMES), rate)); base = 8 + 12 * len(NAMES)
    for n in NAMES:
        x = S[n] if rate == SR else resample_poly(S[n], rate, SR); b = enc(x); hd += struct.pack("<III", base + len(body), len(b), int(n == "CROWD")); body += b + bytes(-len(b) % 4)
    return bytes(hd + body)
(ROOT.parent / "assets/sound/snd.bin").write_bytes(pack(SR, lambda x: (np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())); (ROOT / "nitrofs/snd").mkdir(parents=True, exist_ok=True); b = pack(16000, adpcm); (ROOT / "nitrofs/snd/snd.bin").write_bytes(b)
(ROOT / "source/sound_data.h").write_text("// 자동 생성: tools/mksound.py\n#pragma once\nenum { " + ", ".join("SND_" + n for n in NAMES) + ", SND_COUNT };\n")
W = ROOT / "art/sound"; W.mkdir(exist_ok=True)
for n in NAMES:
    with wave.open(str(W / (n.lower() + ".wav")), "wb") as f: f.setnchannels(1); f.setsampwidth(2); f.setframerate(SR); f.writeframes((np.clip(S[n], -1, 1) * 32767).astype("<i2").tobytes())
print(len(NAMES), "가지, PC", (ROOT.parent / "assets/sound/snd.bin").stat().st_size // 1024, "KB, NDS", len(b) // 1024, "KB", {n: round(len(S[n]) / SR, 2) for n in NAMES})
