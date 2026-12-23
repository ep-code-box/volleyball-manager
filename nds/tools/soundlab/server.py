"""소리 작업실: 중계 대사와 배경 음악을 듣고, 자르고, 고르고, 다시 뽑거나 직접 녹음해 게임에 넣는다.
켜기: 저장소의 '소리 작업실.command' 를 두 번 누른다 (또는 ~/Code/tts_qwen/venv/bin/python nds/tools/soundlab/server.py) → http://localhost:8765
이 맥에서만 열린다. 고른 것은 nds/art/soundlab/ 의 json 에 남고, 원본 소리는 지우지 않는다"""
import json, os, re, subprocess, sys, threading, time, random
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, unquote, urlparse
H = Path(__file__).resolve().parent; NDS = H.parents[1]; ROOT = NDS.parent; D = Path(os.environ.get("SOUNDLAB_DATA", NDS / "art/soundlab")); VO, MU = D / "voice", D / "music"; sys.path.insert(0, str(NDS / "tools/voice")); import lines as LN
PY_VOICE, PY_MUSIC = (Path.home() / p for p in ("Code/tts_qwen/venv/bin/python", "Code/music_ace/venv/bin/python")); PORT = int(os.environ.get("PORT", 8765)); lock = threading.Lock(); JOBS = []; KEY = re.compile(r"^[\w가-힣 .\-]+$")
GROUP = {"START": "경기 시작", "VS": "팀 소개 사이말", "SERVE": "서브", "SERVE_HARD": "강서브", "RECV": "리시브", "SHAKE": "리시브 흔들림", "CHANCE": "찬스볼", "HIT": "공격", "HIT2": "긴 랠리 공격", "TIP": "페인트·연타", "DIG": "디그", "DIG2": "긴 랠리 디그", "TOUCH": "블로킹 터치", "COVER": "블로킹 커버", "RALLY": "랠리 이어짐", "KILL": "득점", "KILL_BIG": "강타 득점", "KILL_SOFT": "페인트 득점", "KILL_TOOL": "블로킹 아웃", "KILL_QUICK": "속공 득점", "KILL_LONG": "긴 랠리 끝", "BLOCK": "블로킹", "ACE": "서브 에이스", "SRV_ERR": "서브 범실", "ATK_ERR": "공격 범실", "RUN": "연속 득점", "SETPT": "세트 포인트", "MATCHPT": "매치 포인트", "SET_END": "세트 끝", "WIN": "승리", "TIMEOUT": "작전 타임", "SUB": "교체", "FOOL": "미끼에 속음", "BEAT": "블로커 따돌림", "BLK_READ": "토스 읽힘", "FEINT": "공격수가 속임", "WRONG": "수비가 속음", "HABIT": "버릇이 읽힘", "PASS": "리시브 아쉬움", "LONG": "긴 랠리", "TIRED": "지침", "CLOSE": "한 점 싸움"}
def jread(p, d=None): return json.load(open(p)) if Path(p).exists() else ({} if d is None else d)
def jwrite(p, v): t = Path(str(p) + ".tmp"); t.write_text(json.dumps(v, ensure_ascii=False, indent=1)); t.replace(p)
def safe(n):
    if not KEY.match(n) or ".." in n: raise ValueError("이름을 쓸 수 없습니다: " + n)
    return n
def clips():
    E = jread(VO / "edit.json"); o = []
    for a, w, lv, say, text in sorted(LN.table(), key=lambda t: (t[0][1] != "_", t[1] != "C")):
        if a[0] in "nz" and a[1] != "_": g = "이름 · 평범한 호명" if a[0] == "n" else "이름 · 환호하는 호명"
        else: g = ("캐스터 · " if w == "C" else "해설위원 · ") + GROUP.get(a.split("_", 1)[1].rsplit("_", 1)[0], a)
        c = VO / "cand" / a; o.append(dict(id=a, who=w, level=lv, say=E.get(a, {}).get("text") or say, text=text, group=g, edit=E.get(a, {}), has=(VO / "raw" / (a + ".wav")).exists(), cand=[dict(file=f.name, **jread(f.with_suffix(".json"))) for f in sorted(c.glob("*.wav"), key=lambda f: f.stat().st_mtime)] if c.exists() else []))
    return o
def songs(): return [dict(file=f.name, **jread(f.with_suffix(".json"))) for f in sorted(MU.glob("*.wav"), key=lambda f: f.stat().st_mtime)]
def run_job(j):
    j["state"] = "도는 중"; j["t0"] = time.time()
    try:
        for cmd, env in j.pop("cmds"):
            p = subprocess.Popen([str(c) for c in cmd], cwd=ROOT, env={**os.environ, **env}, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace"); j["p"] = p
            for l in p.stdout:
                if l.startswith(("후보", "실패")) or re.search(r"마디|음악 \d|error", l): j["log"] = (j["log"] + [l.strip()[:200]])[-12:]; j["done"] += l.startswith("후보")
                j["tail"] = l.strip()[-300:]
            if p.wait(): j["state"] = "그만둠" if j.get("stop") else "실패"; j["log"].append(j.get("tail", "")); return
        j["state"] = "끝"
    except Exception as e: j["state"] = "실패"; j["log"].append(str(e))
def worker():
    while True:
        j = next((j for j in JOBS if j["state"] == "기다림"), None)
        if j: run_job(j)
        else: time.sleep(.4)
def job(name, cmds, total=0): j = dict(id=len(JOBS), name=name, state="기다림", log=[], done=0, total=total, cmds=cmds); JOBS.append(j); return j["id"]
def tmpjson(v): p = D / f".job{time.time_ns()}.json"; p.write_text(json.dumps(v, ensure_ascii=False)); return p
class S(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(s, *a): pass
    def send(s, b, ct="application/json; charset=utf-8", code=200):
        b = json.dumps(b, ensure_ascii=False).encode() if not isinstance(b, bytes) else b; s.send_response(code); s.send_header("Content-Type", ct); s.send_header("Content-Length", str(len(b))); s.send_header("Cache-Control", "no-store"); s.end_headers(); s.wfile.write(b)
    def ok(s):      # 다른 사이트가 이 도구를 부르지 못하게
        h = s.headers.get("Host", ""); o = s.headers.get("Origin"); good = {f"localhost:{PORT}", f"127.0.0.1:{PORT}"}; return h in good and (o is None or urlparse(o).netloc in good)
    def do_GET(s):
        if not s.ok(): return s.send({"error": "이 맥에서만 열립니다"}, code=403)
        u = urlparse(s.path); q = {k: v[0] for k, v in parse_qs(u.query).items()}
        try:
            if u.path == "/": return s.send((H / "index.html").read_bytes(), "text/html; charset=utf-8")
            if u.path == "/api/state": return s.send(dict(clips=clips(), songs=songs(), slots=jread(MU / "music.json")["slots"]))
            if u.path == "/api/jobs": return s.send([{k: v for k, v in j.items() if k not in ("p", "cmds")} | {"sec": round(time.time() - j["t0"]) if j.get("t0") and j["state"] == "도는 중" else 0} for j in JOBS[-12:]])
            if u.path == "/audio/voice": i = safe(q["id"]); f = VO / "cand" / i / safe(q["c"]) if q.get("c") else VO / "raw" / (i + ".wav"); return s.send(f.read_bytes(), "audio/wav")
            if u.path == "/audio/music": return s.send((MU / safe(q["f"])).read_bytes(), "audio/wav")
            s.send({"error": "없음"}, code=404)
        except (FileNotFoundError, ValueError, KeyError) as e: s.send({"error": str(e)}, code=404)
    def do_POST(s):
        if not s.ok(): return s.send({"error": "이 맥에서만 열립니다"}, code=403)
        u = urlparse(s.path); q = {k: v[0] for k, v in parse_qs(u.query).items()}; n = int(s.headers.get("Content-Length", 0))
        if n > 120_000_000: return s.send({"error": "파일이 너무 큽니다"}, code=413)
        b = s.rfile.read(n)
        try:
            if u.path == "/api/voice/upload": i = safe(q["id"]); d = VO / "cand" / i; d.mkdir(parents=True, exist_ok=True); f = d / time.strftime("녹음_%H%M%S.wav"); f.write_bytes(b); jwrite(f.with_suffix(".json"), dict(text="직접 녹음")); return s.send(dict(file=f.name))
            if u.path == "/api/music/upload":
                nm = safe(Path(unquote(q["name"])).stem)[:60]; t = D / ".up"; t.write_bytes(b); r = subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(t), "-ar", "48000", "-ac", "2", str(MU / (nm + ".wav"))], capture_output=True, text=True); t.unlink()
                if r.returncode: return s.send({"error": "읽을 수 없는 소리 파일입니다"}, code=400)
                jwrite(MU / (nm + ".json"), dict(caption="직접 넣은 곡")); return s.send(dict(file=nm + ".wav"))
            v = json.loads(b or b"{}")
            if u.path == "/api/voice/edit":
                with lock: E = jread(VO / "edit.json"); i = safe(v["id"]); e = {k: x for k, x in v["edit"].items() if x not in (None, "") and (k, x) not in (("start", 0), ("pitch", 0), ("gain", 0), ("speed", 1))}; E.pop(i, None); E.update({i: e} if e else {}); jwrite(VO / "edit.json", E)
                return s.send({"ok": 1})
            if u.path == "/api/voice/gen":
                c = [dict(id=safe(x["id"]), who=x["who"], level=int(x["level"]), text=x["text"][:120], style=x.get("style", "")[:300], n=max(1, min(8, int(x["n"]))), seed=random.randint(100, 99999)) for x in v["items"]][:60]
                return s.send(dict(job=job(f"중계 뽑기 · {c[0]['text'][:14]}" + (f" 외 {len(c) - 1}개" if len(c) > 1 else ""), [([PY_VOICE, NDS / "tools/voice/synth.py", VO, "--cand", tmpjson(c)], {})], sum(x["n"] for x in c))))
            if u.path == "/api/music/gen":
                nm = safe(re.sub(r"[^\w가-힣]+", "_", v.get("name") or "곡"))[:30]; t = time.strftime("%H%M%S"); c = [dict(name=f"{nm}_{t}_{k + 1}", caption=v["caption"][:500], bpm=int(v["bpm"]) if v.get("bpm") else None, key=v.get("key", ""), dur=max(10, min(120, int(v["dur"]))), seed=random.randint(1, 10 ** 6)) for k in range(max(1, min(6, int(v["n"]))))]
                return s.send(dict(job=job(f"음악 뽑기 · {nm}", [([PY_MUSIC, H / "music_gen.py", tmpjson(c), MU], {"HF_HUB_OFFLINE": "1", "PYTORCH_ENABLE_MPS_FALLBACK": "1", "TOKENIZERS_PARALLELISM": "false"})], len(c))))
            if u.path == "/api/music/slot":
                with lock: M = jread(MU / "music.json"); assert v["slot"] in M["slots"]; safe(v["e"]["file"]); M["slots"][v["slot"]] = {k: v["e"][k] for k in ("file", "start", "ls", "le", "gain", "loop")}; jwrite(MU / "music.json", M)
                return s.send({"ok": 1})
            if u.path == "/api/music/findloop":
                f = MU / safe(v["file"]); t = D / ".loop.wav"; r = subprocess.run([str(PY_VOICE), str(NDS / "tools/bgm_loop.py"), str(f), str(t), str(v.get("bpm") or 120), "2", str(v.get("min", 15))], capture_output=True, text=True)
                if r.returncode: return s.send({"error": "되풀이할 자리를 찾지 못했습니다"}, code=400)
                a, c = map(int, open(str(t) + ".loop").read().split()); import soundfile as sf; fs = sf.info(str(f)).samplerate; t.unlink(); os.unlink(str(t) + ".loop"); return s.send(dict(ls=a / fs, le=c / fs))
            if u.path == "/api/apply": return s.send(dict(job=job("게임에 넣기", [([PY_VOICE, NDS / "tools/voice/pack.py"], {}), ([PY_VOICE, NDS / "tools/mkmusic.py"], {}), (["make", "-C", "native"], {}), (["make", "-C", "nds", "M3D=1"], {})])))
            if u.path == "/api/stop":
                for j in JOBS:
                    if j["id"] == v["id"] and j["state"] in ("기다림", "도는 중"): j["stop"] = True; p = j.get("p"); j["state"] = "그만둠" if not p else j["state"]; p and p.terminate()
                return s.send({"ok": 1})
            s.send({"error": "없음"}, code=404)
        except (ValueError, KeyError, AssertionError, json.JSONDecodeError) as e: s.send({"error": str(e) or "잘못된 요청"}, code=400)
if __name__ == "__main__":
    for f in D.glob(".job*.json"): f.unlink()
    threading.Thread(target=worker, daemon=True).start(); print(f"소리 작업실: http://localhost:{PORT}  (이 창을 닫으면 꺼집니다)", flush=True); ThreadingHTTPServer(("127.0.0.1", PORT), S).serve_forever()
