"""해설 음성을 뽑는다 (Qwen3-TTS VoiceDesign, Apache 2.0, ~/Code/tts_qwen 가상 환경):  python synth.py 출력폴더 [이름,이름…]
설명만 주고 마디마다 뽑으면 매번 다른 사람이 나온다. 그래서 견본(nds/art/voice/)을 들려주고 그 사람이 이어 말하게 한다. 차분한 대사는 차분한 견본, 외침은 외치는 견본.
씨앗 여러 개 가운데 견본과 같은 사람 같고 길이·높이·억양이 실제 중계에 가까운 것을 고른다. 이미 뽑은 마디는 건너뛴다"""
import os, sys, json
from pathlib import Path
H = Path(__file__).resolve().parent; sys.path.insert(0, str(H)); import lines as LN
from clone import *; from spk import emb
import soundfile as sf
out = Path(sys.argv[1]); (out / "raw").mkdir(parents=True, exist_ok=True); J = LN.table(); cand = json.load(open(sys.argv[3])) if "--cand" in sys.argv else None; only = sys.argv[2].split(",") if len(sys.argv) > 2 and not cand else None
if not cand: json.dump([(a, w, t) for a, w, _, _, t in J], open(out / "list.json", "w"), ensure_ascii=False)
J = sorted((j for j in J if j[0] in only), key=lambda j: only.index(j[0])) if only else sorted(J, key=lambda j: j[0][1] != "_")      # 상황 대사 먼저, 이름은 나중에
AV = H.parents[1] / "art/voice"; m = open_model()
D = {"C": "30대 한국 남자 아나운서. 맑고 시원하게 뻗는 남자 목소리, 굵지 않고 또렷한 발음. ", "A": "27살 한국 여자, 젊고 산뜻한 목소리. "}
TX = {"C_calm": "여기는 인천 체육관입니다. 이다온의 서브, 리시브 좋습니다. 토스 올라갑니다.", "C_rally": "리시브 올라갔고요, 토스는 왼쪽! 엘레나 때렸습니다! 받아 냈어요, 다시 넘어옵니다, 이번에는 가운데!", "C_peak": "올라갑니다, 때렸습니다아! 득점! 드윽점입니다! 이야, 이걸 뚫어 냅니다!",
      "A_calm": "아니 방금 보셨어요? 세터가 한 박자 빨리 줬잖아요. 블로커가 그냥 멈춰 버렸어요!"}
IN = {"C": ("배구 실황 중계. 힘을 빼고 담담하게, 빠르고 또렷하게 상황을 알린다. 고함이 아니다.", "배구 실황 중계. 빠른 랠리를 숨 가쁘게 따라가는 긴박한 말투, 억양이 크게 오르내린다. 마디 끝을 위로 끌어올려 다음 말로 잇는다.", "배구 실황 중계. 랠리가 길어져 놀라고 흥분한 말투, 억양이 크게 솟는다. 끝을 위로 끌어올린다.", "배구 실황 중계의 득점 순간. 낮은 데서 치고 올라가 폭발하는 환호, 음 높이가 크게 솟았다가 끝음절을 길게 끌며 내려온다."),
      "A": ("명장면을 보고 신나서 친구에게 설명하듯 들뜬 말투. 빠르고 생기 있게, 놀란 대목에서만 음이 올라간다.",)}
HZ = {"C": (225, 250, 300, 345), "A": (290,)}; END = {"C": (-1, 2.5, 2.5, -1.5), "A": (-1.5,)}      # 실제 중계에서 잰 높이와 마디 끝 오르내림 (docs/VOLLEYBALL_RESEARCH.md)
REF = {"C": ("C_rally", "C_rally", "C_rally", "C_peak"),      # 차분한 견본을 쓰면 한 옥타브 낮아 다른 사람처럼 들린다 (사용자 "두명 목소리로 들리네")
       "A": ("A_calm",)}
def shape(x):      # 높이, 폭(반음), 끝의 오르내림(반음)
    f, v, _ = librosa.pyin(x.astype(float), fmin=65, fmax=700, sr=FS); q = 12 * np.log2(f[v])
    return (float(np.median(f[v])), float(np.percentile(q, 95) - np.percentile(q, 5)), float(np.median(q[-max(3, len(q) // 5):]) - np.mean(q))) if len(q) > 5 else (0., 0., 0.)
tr = lambda x: librosa.effects.trim(x, top_db=30)[0]
def hz(x): f, v, _ = librosa.pyin(x.astype(float), fmin=65, fmax=700, sr=FS); return float(np.median(f[v])) if v.sum() > 4 else 0.
R = {k: (sf.read(AV / (k + ".wav"))[0].astype(np.float32), t) for k, t in TX.items()}; EM = {k: emb(r[0]) for k, r in R.items()}
S0, SN = int(os.environ.get("SEED0", 1)), int(os.environ.get("SEEDS", 5))
if cand:      # 소리 작업실: 고르지 않고 후보를 있는 대로 내놓는다 (사람이 듣고 고른다)
    for c in cand:
        a, w, lv, s = c["id"], c["who"], c["level"], c["text"]; n = len([q for q in s if "가" <= q <= "힣"]); k = REF[w][min(lv, len(REF[w]) - 1)]; d = out / "cand" / a; d.mkdir(parents=True, exist_ok=True)
        for sd in range(c["seed"], c["seed"] + c["n"]): x = tr(clone(m, s, D[w] + (c.get("style") or IN[w][min(lv, len(IN[w]) - 1)]), R[k][0], R[k][1], sd, 30 + n * 6)); f = d / f"s{sd}.wav"; sf.write(f, x, FS); json.dump(dict(text=s, level=lv, hz=round(hz(x)), sec=round(len(x) / FS, 2)), open(f.with_suffix(".json"), "w"), ensure_ascii=False); print("후보", a, f.name, flush=True)
    raise SystemExit
for a, w, lv, s, _ in J:
    r = out / "raw" / (a + ".wav")
    if r.exists(): continue
    n = len([c for c in s if "가" <= c <= "힣"]); k = REF[w][lv]; best = None
    for sd in range(S0, S0 + SN):
        x = tr(clone(m, s, D[w] + IN[w][lv], R[k][0], R[k][1], sd, 30 + n * 5)); d = len(x) / FS
        if d < .15: continue
        q = float(EM[k] @ emb(x)); sc = 1 - q + max(0, d / ((.4 + n * .19) * (1.25 if lv == 3 else 1)) - 1) + max(0, .085 * n / d - 1) * 3 + (max(0, d / (.155 * n + .3) - 1) if w == "A" else 0)
        p, rg, en = shape(x); sc += abs(np.log2(max(p, 40) / HZ[w][lv])) * .5 + max(0, (5 if w == "C" else 6) - rg) * .05 + min(abs(en - END[w][lv]), 6) * .03
        if best is None or sc < best[0]: best = (sc, x, d, q, sd, p, rg, en)
        if sc < .33: break
    sc, x, d, q, sd, p, rg, en = best; sf.write(r, x, FS); (out / "raw" / (a + ".hz")).write_text(str(p)); print(a, "%.2f초 %d Hz 폭 %.1f 끝 %+.1f 견본과 %.2f 점수 %.2f" % (d, p, rg, en, q, sc), s, flush=True)
print("끝", len(J))
