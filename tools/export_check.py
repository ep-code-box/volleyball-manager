#!/usr/bin/env python3
"""게임이 부르는 스크립트가 내보내기 목록에 모두 있는지 본다 (make -C native export-check).
맥·윈도우는 넣을 파일을 하나씩 적는 방식이라, 새 스크립트를 빠뜨리면 완성된 앱만 켜지지 않는다."""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
used = set()
for f in (ROOT / "scripts").glob("*.gd"):
    used |= set(re.findall(r'load\("(res://scripts/\w+\.gd)"', f.read_text(encoding="utf-8")))
lists = re.findall(r"^export_files=(.*)$", (ROOT / "export_presets.cfg").read_text(encoding="utf-8"), re.M)
missing = sorted({u for u in used for x in lists if u not in x})
print("내보내기 목록에 없다: " + ", ".join(missing) if missing else f"내보내기 목록 {len(lists)}개에 스크립트 {len(used)}개가 모두 있음")
sys.exit(bool(missing))
