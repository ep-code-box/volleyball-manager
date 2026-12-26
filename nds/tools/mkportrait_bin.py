#!/usr/bin/env python3
"""source/portrait_data.c 의 PORTRAIT_LZ 배열 → nitrofs/portrait.bin.

DS 빌드는 초상을 롬 파일 시스템에서 읽는다(source/portrait.c).
portrait.bin 은 생성물이라 레포에 없을 수 있으므로, 원본 PNG 없이도
커밋된 portrait_data.c 에서 그대로 복원한다.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "source/portrait_data.c")
DST = os.path.join(ROOT, "nitrofs/portrait.bin")


def main():
    text = open(SRC, encoding="utf-8").read()
    m = re.search(r"PORTRAIT_LZ\[(\d+)\][^=]*=\s*\{(.*?)\n\};", text, re.S)
    if not m:
        sys.exit("portrait_data.c 에서 PORTRAIT_LZ 배열을 못 찾았다")
    size = int(m.group(1))
    blob = bytes(int(v) for v in re.findall(r"\d+", m.group(2)))
    if len(blob) != size:
        sys.exit(f"PORTRAIT_LZ 크기 불일치: 선언 {size}, 실제 {len(blob)}")
    os.makedirs(os.path.dirname(DST), exist_ok=True)
    with open(DST, "wb") as f:
        f.write(blob)
    print(f"nitrofs/portrait.bin: {len(blob)} bytes")


if __name__ == "__main__":
    main()
