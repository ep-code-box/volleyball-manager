#!/usr/bin/env python3
"""소스(.c/.h)에 쓰인 글자만 골라 Galmuri BDF에서 비트맵 폰트 C 데이터를 만든다.
   python3 tools/mkfont.py  →  source/font_data.c
Galmuri: SIL Open Font License 1.1 (fonts/ 참고)"""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "source")
FONTS = [("reg", "fonts/Galmuri11.bdf"), ("cond", "fonts/Galmuri11-Condensed.bdf")]


def used_chars():
    chars = set(chr(c) for c in range(32, 127))
    chars.update("·—→↔▶▷●…『』「」")
    for fn in os.listdir(SRC):
        if fn.endswith((".c", ".h")) and fn != "font_data.c":
            text = open(os.path.join(SRC, fn), encoding="utf-8").read()
            for s in re.findall(r'"((?:[^"\\]|\\.)*)"', text):
                chars.update(s)
    return sorted(c for c in chars if ord(c) >= 32)


def parse_bdf(path):
    glyphs = {}
    lines = open(os.path.join(ROOT, path), encoding="utf-8", errors="ignore").read().split("\n")
    i = 0
    while i < len(lines):
        if lines[i].startswith("STARTCHAR"):
            enc = dw = bbx = None
            bitmap = []
            i += 1
            while not lines[i].startswith("ENDCHAR"):
                l = lines[i]
                if l.startswith("ENCODING"):
                    enc = int(l.split()[1])
                elif l.startswith("DWIDTH"):
                    dw = int(l.split()[1])
                elif l.startswith("BBX"):
                    bbx = list(map(int, l.split()[1:5]))
                elif l.startswith("BITMAP"):
                    i += 1
                    while not lines[i].startswith("ENDCHAR"):
                        bitmap.append(lines[i].strip())
                        i += 1
                    continue
                i += 1
            if enc is not None and bbx:
                glyphs[enc] = (dw, bbx, bitmap)
        i += 1
    return glyphs


def main():
    chars = used_chars()
    out = ["// 자동 생성: tools/mkfont.py — 직접 고치지 말 것", '#include "font.h"', ""]
    for tag, path in FONTS:
        g = parse_bdf(path)
        cps, data, missing = [], [], []
        for ch in chars:
            cp = ord(ch)
            if cp not in g:
                missing.append(ch)
                continue
            dw, (w, h, xo, yo), bm = g[cp]
            bpr = (w + 7) // 8
            rows = []
            for r in bm[:h]:
                v = int(r, 16) if r else 0
                rows.extend(v.to_bytes(len(r) // 2, "big")[:bpr] if r else bytes(bpr))
            off = len(data)
            data.extend(rows)
            cps.append((cp, dw, w, h, xo, yo, off))
        out.append(f"static const uint8_t {tag}_bits[] = {{")
        for k in range(0, len(data), 24):
            out.append("    " + ", ".join(f"0x{b:02x}" for b in data[k:k + 24]) + ",")
        out.append("};")
        out.append(f"static const Glyph {tag}_glyphs[] = {{")
        for cp, dw, w, h, xo, yo, off in cps:
            out.append(f"    {{0x{cp:04x}, {dw}, {w}, {h}, {xo}, {yo}, {off}}},")
        out.append("};")
        out.append(f"const Font FONT_{tag.upper()} = {{{tag}_glyphs, {len(cps)}, {tag}_bits}};")
        out.append("")
        if missing:
            print(f"[{tag}] 폰트에 없는 글자: {''.join(missing)}", file=sys.stderr)
        print(f"[{tag}] {len(cps)}자, 비트맵 {len(data)}바이트")
    open(os.path.join(SRC, "font_data.c"), "w", encoding="utf-8").write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
