#!/usr/bin/env python3
"""인물 초상(portraits/raw/*.png) → 게임용 8bpp 비트맵 + 96색 팔레트 (source/portrait_data.c/.h)
   python3 tools/mkportrait.py

규격
  - 원본: 세로로 긴 상반신 이미지 (권장 512x640). 위쪽 기준으로 112x136 에 맞춰 자른다 → 얼굴을 위쪽 가운데에 둔다
  - 인물마다 팔레트 96색 (한 화면에 두 명까지: 팔레트 번호 64~159, 160~255)
  - 파일 이름: `인물.png` = 기본 표정, `인물_표정.png` = 그 표정. 인물·표정은 영문 소문자·숫자
    표정: neutral(기본) smile(웃음) sad(슬픔) fierce(결의) surprise(놀람) angry(화남). 없는 표정은 기본으로 대신한다
  - 대본에서는 `@portrait 이름 = 인물` → 대사의 `[웃음]` 등이 표정 이미지로 바뀐다
"""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lz10
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RAW = os.path.join(ROOT, "portraits/raw")
PW, PH, NC = 112, 136, 96
EMOS = ["neutral", "smile", "sad", "fierce", "surprise", "angry"]


def c15(r, g, b):
    return (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)


def convert(path):
    im = Image.open(path).convert("RGB")
    s = max(PW / im.width, PH / im.height)
    im = im.resize((max(PW, round(im.width * s)), max(PH, round(im.height * s))), Image.LANCZOS)
    left = (im.width - PW) // 2
    im = im.crop((left, 0, left + PW, PH))
    q = im.quantize(colors=NC, method=Image.Quantize.MEDIANCUT, kmeans=4, dither=Image.Dither.NONE)
    pal = (q.getpalette() or [])[:NC * 3]
    pal += [0] * (NC * 3 - len(pal))
    return list(q.getdata()), [c15(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]) for i in range(NC)], q.convert("RGB")


def main():
    files = sorted(f[:-4] for f in os.listdir(RAW) if f.endswith(".png")) if os.path.isdir(RAW) else []
    if not files:
        sys.exit("portraits/raw/ 에 초상이 없다 (portraits/gen.sh 로 만든다)")
    chars = {}     # 인물 → {표정: 파일}
    for n in files:
        if not re.fullmatch(r"[a-z0-9]+(_[a-z]+)?", n):
            sys.exit(f"초상 파일 이름은 `인물.png` 또는 `인물_표정.png` (영문 소문자·숫자): {n}.png")
        ch, _, emo = n.partition("_")
        emo = emo or "neutral"
        if emo not in EMOS:
            sys.exit(f"모르는 표정 '{emo}' ({n}.png). 가능: {', '.join(EMOS)}")
        chars.setdefault(ch, {})[emo] = n
    for ch, d in chars.items():
        if "neutral" not in d:
            sys.exit(f"{ch}: 기본 표정 {ch}.png 가 없다")
    names = sorted(chars)
    images = [(ch, emo, chars[ch][emo]) for ch in names for emo in EMOS if emo in chars[ch]]
    h = ["// 자동 생성: tools/mkportrait.py (portraits/raw/*.png)", "#pragma once", "#include <stdint.h>", "",
         f"#define PT_W {PW}", f"#define PT_H {PH}", f"#define PT_NCOL {NC}",
         "enum { " + ", ".join("PE_" + e.upper() for e in EMOS) + ", PE_COUNT };   // 표정", "enum {   // 인물"]
    h += [f"    PTC_{n.upper()}," for n in names] + ["    PTC_COUNT", "};", "enum {   // 이미지 (인물 × 표정)"]
    h += [f"    PT_{ch.upper()}_{emo.upper()}," for ch, emo, _ in images] + ["    PT_COUNT", "};",
          "extern const int16_t PORTRAIT_OF[PTC_COUNT][PE_COUNT];   // 인물·표정 → 이미지 번호 (없는 표정은 기본)",
          "extern const uint8_t PORTRAIT_LZ[];          // 이미지마다 LZ77 압축 (portrait_blit 이 풀어 쓴다)",
          "extern const uint32_t PORTRAIT_OFF[PT_COUNT];",
          "extern const uint16_t PORTRAIT_PAL[PT_COUNT][PT_NCOL];"]
    c = ["// 자동 생성: tools/mkportrait.py", '#include "portrait_data.h"', "",
         ]
    pals, previews = [], []
    blob, offs = bytearray(), []
    for ch, emo, fn in images:
        pix, pal, prev = convert(os.path.join(RAW, fn + ".png"))
        pals.append(pal)
        previews.append(prev)
        offs.append(len(blob))
        blob += lz10.compress(bytes(pix))
    # DS 는 실행 메모리가 모자라 롬 파일(nitrofs/portrait.bin)에서 한 장씩 읽는다. PC 판과 SPR_IN_RAM 롬만 배열을 쓴다
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../nitrofs/portrait.bin"), "wb") as f: f.write(blob)
    big = max(b - a for a, b in zip(offs, offs[1:] + [len(blob)])); h.append(f"#define PORTRAIT_LZ_MAX {big + 8}")
    c.append("#if defined(SPIKE_HOST) || defined(SPR_IN_RAM)")
    c.append(f"const uint8_t PORTRAIT_LZ[{len(blob)}] __attribute__((aligned(4))) = {{")
    for k in range(0, len(blob), 64):
        c.append("    " + ",".join(str(v) for v in blob[k:k + 64]) + ",")
    c.append("};\n#endif")
    c.append("const uint32_t PORTRAIT_OFF[PT_COUNT] = {" + ",".join(map(str, offs)) + "};")
    c.append("const uint16_t PORTRAIT_PAL[PT_COUNT][PT_NCOL] = {")
    for pal in pals:
        c.append("    {" + ",".join(str(v) for v in pal) + "},")
    c.append("};")
    idx = {(ch, emo): i for i, (ch, emo, _) in enumerate(images)}
    c.append("const int16_t PORTRAIT_OF[PTC_COUNT][PE_COUNT] = {")
    for ch in names:
        c.append("    {" + ",".join(str(idx.get((ch, e), idx[(ch, "neutral")])) for e in EMOS) + "},")
    c.append("};")
    # 선수 이름 → 얼굴 (portraits/names.tsv: 키|이름)
    nm = []
    npath = os.path.join(ROOT, "portraits/names.tsv")
    if os.path.exists(npath):
        for ln in open(npath, encoding="utf-8"):
            ln = ln.strip()
            if not ln or ln.startswith("#"):
                continue
            k, _, who = ln.partition("|")
            if k in names:
                nm.append((who, k))
    h.append("int portrait_for_name(const char *name);   // 선수 이름 → 인물 번호 (PTC_*), 없으면 -1")
    c.append("#include <string.h>")
    c.append("int portrait_for_name(const char *name) {")
    for who, k in nm:
        c.append(f'    if (!strcmp(name, "{who}")) return PTC_{k.upper()};')
    c.append("    return -1;")
    c.append("}")
    open(os.path.join(ROOT, "source/portrait_data.h"), "w").write("\n".join(h) + "\n")
    open(os.path.join(ROOT, "source/portrait_data.c"), "w").write("\n".join(c) + "\n")
    sheet = Image.new("RGB", (len(images) * (PW + 4), PH), (30, 30, 30))
    for i, p in enumerate(previews):
        sheet.paste(p, (i * (PW + 4), 0))
    os.makedirs(os.path.join(ROOT, "gfx"), exist_ok=True)
    sheet.save(os.path.join(ROOT, "gfx/portraits_preview.png"))
    print(f"초상 인물 {len(names)}명, 이미지 {len(images)}장: " + ", ".join(f"{ch}({'/'.join(d)})" for ch, d in sorted(chars.items())))


if __name__ == "__main__":
    main()
