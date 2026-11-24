"""GBA/DS BIOS LZ77(0x10) 압축 — swiDecompressLZSSWram 으로 푼다.
   header: 0x10 | 원본 크기(24비트), 그 뒤 8블록마다 플래그 1바이트(1 = 참조, 0 = 원문)"""


def compress(data: bytes) -> bytes:
    n = len(data)
    out = bytearray([0x10, n & 0xFF, (n >> 8) & 0xFF, (n >> 16) & 0xFF])
    i = 0
    # 3바이트 접두 → 최근 위치 목록 (빠른 탐색)
    table = {}
    while i < n:
        flag_pos = len(out)
        out.append(0)
        flags = 0
        for bit in range(8):
            if i >= n:
                break
            best_len, best_off = 0, 0
            if i + 3 <= n:
                key = data[i:i + 3]
                for p in reversed(table.get(key, [])[-48:]):
                    off = i - p
                    if off > 4096:
                        break
                    if off < 2:      # VRAM 안전(1바이트 뒤 참조 금지)까지는 필요 없지만 WRAM 해제는 1도 된다
                        continue
                    l = 3
                    while l < 18 and i + l < n and data[p + l] == data[i + l]:
                        l += 1
                    if l > best_len:
                        best_len, best_off = l, off
                        if l == 18:
                            break
            if best_len >= 3:
                flags |= 0x80 >> bit
                d = best_off - 1
                out.append(((best_len - 3) << 4) | (d >> 8))
                out.append(d & 0xFF)
                for k in range(best_len):
                    if i + k + 3 <= n:
                        table.setdefault(data[i + k:i + k + 3], []).append(i + k)
                i += best_len
            else:
                out.append(data[i])
                if i + 3 <= n:
                    table.setdefault(data[i:i + 3], []).append(i)
                i += 1
        out[flag_pos] = flags
    while len(out) % 4:
        out.append(0)
    return bytes(out)


def decompress(buf: bytes) -> bytes:   # 검증용
    n = buf[1] | (buf[2] << 8) | (buf[3] << 16)
    out = bytearray()
    i = 4
    while len(out) < n:
        f = buf[i]; i += 1
        for bit in range(8):
            if len(out) >= n:
                break
            if f & (0x80 >> bit):
                b1, b2 = buf[i], buf[i + 1]; i += 2
                l = (b1 >> 4) + 3
                d = ((b1 & 15) << 8 | b2) + 1
                for _ in range(l):
                    out.append(out[-d])
            else:
                out.append(buf[i]); i += 1
    return bytes(out)
