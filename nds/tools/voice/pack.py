"""뽑아 둔 해설 음성(synth.py 결과)을 게임 파일로 묶는다: python3 nds/tools/voice/pack.py  (기본: nds/art/soundlab/voice)
→ assets/sound/voice.bin (PC 32kHz), nds/nitrofs/snd/voice.bin (DS 16kHz, 둘 다 IMA ADPCM), nds/source/voice_data.h"""
import sys, json, struct, subprocess
from pathlib import Path
import numpy as np
from scipy.signal import resample_poly
H = Path(__file__).resolve().parent; ROOT = H.parents[1]; sys.path.insert(0, str(H)); import lines as LN
src = Path(sys.argv[1]) if len(sys.argv) > 1 else H.parents[1] / "art/soundlab/voice"; EDIT = json.load(open(src / "edit.json")) if (src / "edit.json").exists() else {}      # 소리 작업실에서 고치고 고른 것
L = json.load(open(src / "list.json"))
STEP = [7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767]
IDX = [-1, -1, -1, -1, 2, 4, 6, 8]
def adpcm(x, head):
    x = np.clip(x * 32767, -32767, 32767).astype(int).tolist(); p, i = (x[0], 20) if head else (0, 0); o = bytearray(struct.pack("<hH", p, i)) if head else bytearray(); nib = []
    for s in x[1:] if head else x:
        st = STEP[i]; df = s - p; c = 8 if df < 0 else 0; df = abs(df); dq = st >> 3
        if df >= st: c |= 4; df -= st; dq += st
        if df >= st >> 1: c |= 2; df -= st >> 1; dq += st >> 1
        if df >= st >> 2: c |= 1; dq += st >> 2
        p = max(-32767, min(32767, p - dq if c & 8 else p + dq)); i = max(0, min(88, i + IDX[c & 7])); nib.append(c)
    nib += [0] * (-len(nib) % 8)
    for a, b in zip(nib[::2], nib[1::2]): o.append(a | b << 4)
    return bytes(o)
TOP = (240, 285, 315, 400)
SR = 44100      # 빠르기는 조금 더 빠르게
FX = "highpass=f=90,equalizer=f=3000:t=q:w=1:g=3,acompressor=threshold=-20dB:ratio=3:attack=4:release=90:makeup=3"
HZ = {"C": (225, 345, 385, 410), "A": (235, 280)}; LV = {a: (w, lv) for a, w, lv, _, _ in LN.table()}
def load(k):
    if not (src / "raw" / (k + ".hz")).exists(): print("아직 없음:", k); return np.zeros(441), SR
    w, lv = LV[k]; p = float((src / "raw" / (k + ".hz")).read_text()); v = min(max((TOP[lv] / max(p, 60)), .88), 1) if w == "C" else 1      # 랠리 대사가 득점 외침만큼 높으면 살짝 낮춰 올라갈 자리를 남긴다
    e = EDIT.get(k, {}); wav = src / "cand" / k / e["src"] if e.get("src") else src / "raw" / (k + ".wav")
    if e.get("src"): v = 1      # 직접 고른 후보는 높이를 건드리지 않는다
    v *= 2 ** (e.get("pitch", 0) / 12); sp = (1.08 if w == "C" else 1.05) * e.get("speed", 1); cut = f"atrim={e.get('start', 0):.4f}:{e['end']:.4f},asetpts=PTS-STARTPTS," if e.get("end") else ""
    f = cut + f"aresample=48000,asetrate={int(48000 * v)},aresample=48000,atempo={sp / v:.4f},"
    b = subprocess.run(["ffmpeg", "-v", "error", "-i", str(wav), "-af", f + FX, "-ar", str(SR), "-ac", "1", "-f", "f32le", "-"], capture_output=True, check=True).stdout; x = np.frombuffer(b, "<f4").astype(float)
    n = int(.006 * SR); x[:n] *= np.linspace(0, 1, n); x[-3 * n:] *= np.linspace(1, 0, 3 * n); return x / (np.abs(x).max() + 1e-9) * min(LOUD[k] * 10 ** (e.get("gain", 0) / 20), .98), SR
LOUD = {a: (.74, .84, .9, .95)[lv] if w == "C" else .95 for a, w, lv, _, _ in LN.table()}
X = [load(k) for k, _, _ in L]; MS = [int(len(x) / fs * 1000) for x, fs in X]
def pack(rate, head):
    base = 8 + 8 * len(X); hd = bytearray(struct.pack("<II", len(X), rate)); body = bytearray()
    for x, fs in X:
        b = adpcm(np.clip(resample_poly(x, rate, fs), -.98, .98), head); hd += struct.pack("<II", base + len(body), len(b)); body += b + bytes(-len(b) % 4)
    return bytes(hd + body)
a, b = pack(32000, False), pack(16000, True); (ROOT.parent / "assets/sound/voice.bin").write_bytes(a); (ROOT / "nitrofs/snd/voice.bin").write_bytes(b)
mx = max(struct.unpack_from("<II", b, 8 + 8 * i)[1] for i in range(len(X)))
G, i = [], 0
nn = sum(k[0] == "n" for k, _, _ in L); nt = sum(k[0] == "t" for k, _, _ in L); i = 2 * nn      # 평범한 호명, 환호하는 호명, 대사
for who, T in (("C", LN.C), ("A", LN.A)):
    for g, v in T.items():
        v = v[1] if who == "C" else v; G.append((f"{who}_{g}", i, len(v))); i += len(v)
assert i == len(X)
(ROOT / "source/voice_data.h").write_text("// 자동 생성: tools/voice/pack.py\n#pragma once\n#include <stdint.h>\n"
 + f"#define VO_CLIPS {len(X)}\n#define VO_NAMES {nn}   // 앞쪽은 선수·팀 이름\n#define VO_MAX_BYTES {mx}\n"
 + "#ifdef VOICE_IMPL\nstatic const char *const VO_NAME[VO_NAMES] = {" + ", ".join(f'"{t}"' for _, _, t in L[:nn]) + "};\n"
 + "static const uint16_t VO_MS[VO_CLIPS] = {" + ", ".join(map(str, MS)) + "};\n"
 + "static const struct { uint16_t first, n; } VO_GROUP[] = {" + ", ".join(f"{{{f}, {n}}}" for _, f, n in G) + "};\n#endif\n"
 + "enum { " + ", ".join("VO_" + g for g, _, _ in G) + ", VO_GROUPS };\n")
print(len(X), "마디", round(sum(MS) / 1000), "초, PC", len(a) // 1024, "KB, DS", len(b) // 1024, "KB, 가장 긴 마디", max(MS), "ms", mx, "B")
