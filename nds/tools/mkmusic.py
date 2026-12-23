"""고른 배경 음악을 게임 파일로 묶는다 (~/Code/tts_qwen/venv/bin/python nds/tools/mkmusic.py). 어느 곡을 어디서 되풀이할지는 nds/art/soundlab/music/music.json (소리 작업실에서 고친다)
→ assets/sound/music.bin (PC 32kHz 두 채널), nds/nitrofs/snd/music.bin (DS 16kHz 한 채널), 둘 다 IMA ADPCM. nds/source/music_data.h
칸마다: 자리, 바이트, 전체 표본 수, 되풀이 시작 표본(되풀이 안 하면 -1), 되풀이 시작에서의 해독기 상태(DS)"""
import json, struct
from pathlib import Path
import numpy as np, soundfile as sf
from numba import njit
from scipy.signal import resample_poly, butter, sosfilt
ROOT = Path(__file__).resolve().parents[1]; SRC = ROOT / "art/soundlab/music"; S = json.load(open(SRC / "music.json"))["slots"]; SLOT = ["title", "match", "tense", "story", "win", "lose"]
STEP = np.array([7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767]); IDX = np.array([-1, -1, -1, -1, 2, 4, 6, 8])
@njit
def enc(x, mark):      # → 니블들, mark 표본 직전의 (예측값, 걸음)
    p, i = 0, 0; o = np.zeros(len(x), np.uint8); mp, mi = 0, 0
    for n in range(len(x)):
        if n == mark: mp, mi = p, i
        st = STEP[i]; df = x[n] - p; c = 0
        if df < 0: c = 8; df = -df
        dq = st >> 3
        if df >= st: c |= 4; df -= st; dq += st
        if df >= st >> 1: c |= 2; df -= st >> 1; dq += st >> 1
        if df >= st >> 2: c |= 1; dq += st >> 2
        p = p - dq if c & 8 else p + dq; p = max(-32767, min(32767, p)); i = max(0, min(88, i + IDX[c & 7])); o[n] = c
    return o, mp, mi
def cut(e, rate):
    x, fs = sf.read(SRC / e["file"]); x = x if x.ndim == 2 else np.stack([x, x], 1); a, b, l = (int(e[k] * fs) for k in ("start", "le", "ls")); b = min(b, len(x)); y = x[a:b].copy(); l -= a
    if e["loop"]: n = min(int(.03 * fs), l) if l > 0 else 0
    else: n = 0; m = min(int(.6 * fs), len(y)); y[-m:] *= np.linspace(1, 0, m)[:, None]
    if n: t = np.linspace(0, 1, n)[:, None]; y[-n:] = y[-n:] * np.sqrt(1 - t) + x[a + l - n:a + l] * np.sqrt(t)      # 끝을 처음 앞의 소리로 녹여 넣는다
    r = np.sqrt((y ** 2).mean()); y = np.stack([resample_poly(y[:, c], rate, fs) for c in (0, 1)], 1); g = .11 / r * 10 ** (e.get("gain", 0) / 20); y = y * g; return np.tanh(y * 1.1) / np.tanh(1.1), (int(l * rate / fs) if e["loop"] else -1)
def build(rate, ch):
    hd, body = bytearray(struct.pack("<II", len(SLOT), rate)), bytearray(); base = 8 + 24 * len(SLOT)
    for k in SLOT:
        y, l = cut(S[k], rate); y = y if ch == 2 else sosfilt(butter(1, 120, "high", fs=rate, output="sos"), y.mean(1))[:, None]; n = len(y) // 4 * 4; l = l // 2 * 2 if l >= 0 else l; q = [enc(np.clip(y[:n, c] * 32767, -32767, 32767).astype(np.int64), l) for c in range(ch)]
        z = [(v[0][0::2] | v[0][1::2] << 4) for v in q]; b = np.stack(z, 1).ravel().tobytes() if ch == 2 else z[0].tobytes(); hd += struct.pack("<IIIihh4x", base + len(body), len(b), n, l, q[0][1], q[0][2]); body += b + bytes(-len(b) % 4)
    return bytes(hd + body)
a, b = build(32000, 2), build(16000, 1); (ROOT.parent / "assets/sound/music.bin").write_bytes(a); (ROOT / "nitrofs/snd/music.bin").write_bytes(b)
(ROOT / "source/music_data.h").write_text("// 자동 생성: tools/mkmusic.py\n#pragma once\nenum { " + ", ".join("MU_" + k.upper() for k in SLOT) + ", MU_COUNT };\n"); print("음악", len(SLOT), "곡, PC", len(a) // 1024, "KB, DS", len(b) // 1024, "KB")
