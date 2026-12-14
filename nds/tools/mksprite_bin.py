#!/usr/bin/env python3
"""선수 그림 압축 데이터를 롬 파일 시스템(NitroFS)용 파일로 뽑는다 (v0.3 2단계, docs/PLAN_v0.3.0.md 축 B).
  python3 tools/mksprite_bin.py   → nitrofs/spr_lz.bin  (make 가 sprite_data.c 가 바뀔 때 부른다)

source/sprite_data.c 는 그대로 둔다 (tools/mksprite.py 자동 생성, 다른 도구 20여 개가 거기서 SPR_LZ 를 읽는다).
NDS 판은 SPR_LZ 배열을 참조하지 않아 링커(--gc-sections)가 버리고, 같은 바이트를 이 파일에서 읽는다.
파일 모양: SPR_LZ 바이트 그대로 (프레임 위치는 롬 안 SPR_LZ_OFF 표). 끝에 4바이트 표식 없음."""
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
from preview_sprite_color import array

root = Path(__file__).resolve().parents[1]
src = (root / 'source/sprite_data.c').read_text()
blob, offs = bytes(array(src, 'SPR_LZ')), array(src, 'SPR_LZ_OFF')
assert offs[0] == 0 and all(a < b for a, b in zip(offs, offs[1:])) and offs[-1] < len(blob), 'SPR_LZ_OFF 순서 이상'
sizes = [b - a for a, b in zip(offs, list(offs[1:]) + [len(blob)])]
out = root / 'nitrofs/spr_lz.bin'
out.parent.mkdir(exist_ok=True)
if not out.exists() or out.read_bytes() != blob:
    out.write_bytes(blob)
print(f'spr_lz.bin {len(blob)} 바이트, 프레임 {len(offs)}장, 가장 큰 압축 프레임 {max(sizes)} 바이트')
