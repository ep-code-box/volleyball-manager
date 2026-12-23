"""뽑은 곡에서 되풀이 구간을 찾는다: 마디 경계에서 앞뒤가 가장 닮은 두 곳을 골라, 끝에서 처음으로 부드럽게 이어지게 한다
python bgm_loop.py 입력.wav 출력.wav 빠르기 [가장 이른 시작초] [가장 짧은 길이초]  → 출력: [도입 + 되풀이 구간], 화면에 되풀이 시작 위치(초)"""
import sys, numpy as np, soundfile as sf, librosa
src, dst, bpm = sys.argv[1], sys.argv[2], float(sys.argv[3]); lo = float(sys.argv[4]) if len(sys.argv) > 4 else 2; mn = float(sys.argv[5]) if len(sys.argv) > 5 else 20
x, fs = sf.read(src); m = x.mean(1).astype(np.float32); y = librosa.resample(m, orig_sr=fs, target_sr=22050); H = 512; hop = H / 22050
r = librosa.feature.rms(y=y, hop_length=H)[0]; k = np.where(r > r.max() * .12)[0]; end = k[-1] * hop - 1.2
F = np.vstack([librosa.util.normalize(librosa.feature.chroma_cqt(y=y, sr=22050, hop_length=H), axis=0) * 1.2, librosa.feature.mfcc(y=y, sr=22050, n_mfcc=13, hop_length=H)[1:] / 60, librosa.util.normalize(librosa.onset.onset_strength(y=y, sr=22050, hop_length=H))[None] * .8, r[None] / r.max()])
_, bt = librosa.beat.beat_track(y=y, sr=22050, hop_length=H, start_bpm=bpm, tightness=300); b = bt * hop; W = int(4 * 60 / bpm / hop); best = None
for i, a in enumerate(b):
    if a < lo: continue
    for c in b[i + 8::4]:      # 넉 박자 단위로 떨어진 곳끼리
        if c - a < mn or c > end: continue
        p, q = int(a / hop), int(c / hop)
        if q + W // 2 >= F.shape[1]: continue
        d = float(np.abs(F[:, p - W // 2:p + W // 2] - F[:, q - W // 2:q + W // 2]).mean()) - .0004 * (c - a)
        if best is None or d < best[0]: best = (d, a, c)
d, a, c = best; ia, ic, n = int(a * fs), int(c * fs), int(.045 * fs); w = m[ia - n:ia + n]; S = int(.03 * fs); z = m[ic - n - S:ic + n + S]; cc = np.correlate(z, w, "valid"); ic += int(cc.argmax()) - S      # 파형까지 맞춘다
X = int(.03 * fs); t = np.linspace(0, 1, X)[:, None]; o = x[:ic].copy(); o[-X:] = o[-X:] * np.sqrt(1 - t) + x[ia - X:ia] * np.sqrt(t)
sf.write(dst, o, fs); print("%s 되풀이 %.2f → %.2f초 (%.1f초), 차이 %.3f, 이음매 %.4f" % (src.split("/")[-1], ia / fs, ic / fs, (ic - ia) / fs, d, abs(o[-1] - x[ia]).max())); open(dst + ".loop", "w").write("%d %d" % (ia, ic))
