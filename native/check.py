#!/usr/bin/env python3
"""모든 검사를 한 번에: make -C native check
- native/Makefile 의 검사 목표를 스스로 찾아 네 개씩 같이 돌린다 (기계가 바쁘면 JOBS=2 처럼 줄인다). 새 검사는 이름을 ...-check 로 지으면 저절로 들어간다.
- 하나라도 실패하면 실패로 끝난다.
- 검사가 잰 수치를 native/baseline.txt (지난번 기준)와 견줘 달라진 줄을 보여 준다. 실패는 아니고 "이게 이랬나?"를 알아보기 위한 것이다.
  바뀐 것이 의도한 것이면 make -C native check ACCEPT=1 로 기준을 새로 적고 같이 커밋한다.
- 규격 문서(docs/ENGINE_SPEC.md)의 수치와 코드의 #define, 문서가 부르는 검사 이름이 맞는지도 본다."""
import os, re, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
BASE = HERE / "baseline.txt"
MAKE = (HERE / "Makefile").read_text(encoding="utf-8")
MANY = ["jump-check", "rules-check", "walk-check", "pass", "net-play-check"]
VARY = ["net-play-check", "relay-check"]      # 돌릴 때마다 수치가 달라 성공·실패만 본다
EXTRA = {"contact": ["M3D=1"], "pass": [], "height": [], "duel": [], "engine-print": [], "stats": []}
found = re.findall(r"^([a-z0-9-]+-check):", MAKE, re.M)
names = list(EXTRA) + found


def spec():
    text = (ROOT / "docs/ENGINE_SPEC.md").read_text(encoding="utf-8")
    code = "\n".join((ROOT / "nds/source" / f).read_text(encoding="utf-8") for f in ("view.c", "engine.c", "net.c"))
    bad = []
    rows = re.findall(r"^\| `([A-Z][A-Z0-9_]+)` \| ([^|]+?) \|", text, re.M)
    for name, want in rows:
        got = {re.sub(r"\s*//.*", "", x).strip().strip('"').rstrip("f").strip("()") for x in re.findall(rf"^\s*#define {name} +(.+)$", code, re.M)}
        if want.strip() not in {g.rstrip("f") for g in got}:
            bad.append(f"문서의 {name} = {want}, 코드는 {', '.join(sorted(got)) or '없음'}")
    for c in sorted(set(re.findall(r"`([a-z0-9-]+-check)`", text))):
        if c not in found:
            bad.append(f"문서에 적힌 검사 {c} 가 Makefile 에 없다")
    # 함수 이름은 화면 장치를 만지는 파일(DS 의 main.c·live3d.c·r3d.h, PC 의 native/host.c)에서도 찾는다: 규격 C5·N9 의 담당 코드가 거기 있다. 수치(#define)는 위 세 파일에서만 본다
    hw = "\n".join(p.read_text(encoding="utf-8") for p in (ROOT / "nds/source/main.c", ROOT / "nds/source/live3d.c", ROOT / "nds/source/r3d.h", HERE / "host.c"))
    for fn in sorted(set(re.findall(r"`([a-z_0-9]+)\(\)`", text))):
        if not re.search(rf"\b{fn}\(", code + "\n" + hw):
            bad.append(f"문서에 적힌 함수 {fn}() 가 코드에 없다")
    return rows, bad


def run(name):
    t = time.time()
    p = subprocess.run(["make", "-C", str(HERE), name, *EXTRA.get(name, [])], capture_output=True, text=True, errors="replace")
    keep = [l.rstrip() for l in p.stdout.splitlines() if l.strip() and not re.match(r"(cc |make|python3|deno|\s*@)", l)]
    return name, p.returncode, sorted(keep) if name in MANY else keep, p.stderr, time.time() - t


def main():
    rows, bad = spec()
    print(f"규격 문서: 수치 {len(rows)}개 확인" + "".join("\n  ✗ " + b for b in bad), flush=True)
    result = {}
    many = [n for n in names if n in MANY]      # 스스로 서너 개씩 나눠 도는 것은 하나씩, 나머지는 네 개씩 (컴퓨터에 여덟 개까지만)
    with ThreadPoolExecutor(1) as one, ThreadPoolExecutor(max(1, int(os.environ.get("JOBS", "4")))) as pool:
        jobs = [one.submit(run, n) for n in many] + [pool.submit(run, n) for n in names if n not in many]
        for job in as_completed(jobs):
            name, rc, out, err, sec = job.result()
            result[name] = out
            print(f"{'✓' if rc == 0 else '✗'} {name} ({sec:.0f}초)", flush=True)
            if rc:
                bad.append(name)
                print("\n".join("    " + l[:220] for l in (out[-6:] + [e for e in err.splitlines() if "Assert" in e or "rror" in e][-4:])))
    now = "".join(f"== {n}\n" + "".join(l + "\n" for l in result[n]) for n in sorted(result) if n not in VARY)
    old = BASE.read_text(encoding="utf-8") if BASE.exists() else ""
    if os.environ.get("ACCEPT") and not bad:
        BASE.write_text(now, encoding="utf-8")
        print("기준을 새로 적었다: native/baseline.txt")
    elif now != old:
        part = lambda s: {b.split("\n", 1)[0]: b.split("\n", 1)[1].splitlines() for b in re.split(r"^== ", s, flags=re.M)[1:]}
        a, b = part(old), part(now)
        print("\n지난 기준과 달라진 수치 (의도한 것이면 ACCEPT=1):")
        for n in sorted(b):
            if a.get(n) != b[n]:
                print(f"  [{n}]")
                for l in [x for x in a.get(n, []) if x not in b[n]][:6]: print("   - " + l[:200])
                for l in [x for x in b[n] if x not in a.get(n, [])][:6]: print("   + " + l[:200])
    else:
        print("수치는 지난 기준과 모두 같다")
    print(f"\n검사 {len(names)}가지, " + (f"실패 {len(bad)}: " + ", ".join(bad) if bad else "모두 통과"))
    return bool(bad)


if __name__ == "__main__":      # 다른 스크립트가 spec() 만 불러 쓸 때 검사 전체가 돌지 않게
    sys.exit(main())
