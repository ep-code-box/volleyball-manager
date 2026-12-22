"""export.py 에 줄 작업 파일. 종류마다 25장: 앞 동작 20장(0~19), 눈(20), 타격 3장(21~23), 마무리(24)"""
import json, sys, os
T = os.path.dirname(os.path.abspath(__file__)); R = os.path.dirname(os.path.dirname(os.path.dirname(T))); W = sys.argv[1]
base = json.load(open(R + "/nds/art/model3d/jobs.json"))["공통"]; P = R + "/nds/tools/blender/poses/"
KINDS = {      # 자세, 앞 동작 구간, 타격 세 장, 마무리 각도
    "spike": (T + "/spike_cut.json", (-.40, -.13), (-.055, -.035, -.012), 22, -5),
    "serve": (P + "serve_spike.json", (-.45, -.14), (-.055, -.035, -.012), 38, 5),
    "dig": (P + "dive.json", (-.34, -.09), (-.11, -.08, -.05), 14, -7),
    "block": (P + "block.json", (-.32, -.05), (-.08, -.04, 0.0), 30, -4)}
def write(name, **k):
    j = dict(base, vrm=R + "/nds/art/model3d/player_v16.glb", hair="long", bangs="part", out=W + "/out", size=[960, 540], fps=120, frames=f"{W}/frames_{name}.json", freestyle=0, line=0, merge=False, fine=False, face_clean=False, subsurf=0, **k)
    json.dump(j, open(f"{W}/job_{name}.json", "w")); print(name)
for i, (k, (pose, (a, b), hits, yaw, roll)) in enumerate(KINDS.items()):
    plan = [[i * 25 + n, k + "A", a + (b - a) * (1 - (1 - n / 19) ** 1.7)] for n in range(20)] + [[i * 25 + 21 + n, k + "B", t] for n, t in enumerate(hits)]
    if k == "spike": plan.append([20, "eye", -.16])
    write(k, poses=pose, key0=json.load(open(pose))["keys"][0]["t"], plan=plan, kind=k, hit=hits[2])
    write(k + "_card", poses=T + "/finish.json", key0=0.0, plan=[[i * 25 + 24, "card", .1]], kind=k, hit=0, fyaw=yaw, froll=roll)
