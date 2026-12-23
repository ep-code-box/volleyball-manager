"""글로 적은 분위기대로 곡을 뽑는다 (ACE-Step 1.5, MIT, ~/Code/music_ace). 소리 작업실이 부른다: python music_gen.py 할일.json 출력폴더"""
import json, os, sys, time
from pathlib import Path
J = json.load(open(sys.argv[1])); out = Path(sys.argv[2]).resolve(); SRC = Path.home() / "Code/music_ace/src"; sys.path.insert(0, str(SRC)); os.chdir(SRC)
from acestep.handler import AceStepHandler
from acestep.inference import GenerationConfig, GenerationParams, generate_music
h = AceStepHandler(); h.initialize_service(project_root=str(SRC), config_path="acestep-v15-turbo", device="auto", offload_to_cpu=False)
for j in J:
    p = GenerationParams(caption=j["caption"], lyrics="[Instrumental]", instrumental=True, bpm=j.get("bpm") or None, keyscale=j.get("key", ""), timesignature="4", duration=j["dur"], inference_steps=8, seed=j["seed"], shift=3.0, thinking=False, use_cot_metas=False, use_cot_caption=False, use_cot_language=False)
    r = generate_music(h, None, p, GenerationConfig(batch_size=1, use_random_seed=False, seeds=[j["seed"]], audio_format="wav"), save_dir=str(out / "tmp"))
    if not r.success: print("실패", j["name"], str(r.error)[:200], flush=True); continue
    os.replace(r.audios[0]["path"], out / (j["name"] + ".wav")); json.dump(j, open(out / (j["name"] + ".json"), "w"), ensure_ascii=False); print("후보", j["name"], flush=True)
