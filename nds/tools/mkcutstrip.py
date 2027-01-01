#!/usr/bin/env python3
# 컷신 모델(cut3d.bin)의 삼각형을 이어지는 띠로 묶은 차례표를 만든다 → nitrofs_3d/cutstrip.bin (빌드가 cut3d.bin 이 바뀌면 다시 돌린다)
# 3D 칩에 낱개 삼각형으로 보내면 점이 면마다 셋인데 띠로는 한둘이면 된다. 모양·방향·그림 자리는 그대로이고 보내는 차례만 다르다.
# 파일: 'CTST', cut3d.bin 크기, 표[머리 모양×3] = {자리, 부분마다 점 수 4}, 그 뒤 모서리 번호 u16 (맨 위 비트 = 새 띠의 첫 점)
import heapq, os, re, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__)); DIR = os.path.join(HERE, '..', 'nitrofs_3d')
src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(DIR, 'cut3d.bin'); dst = sys.argv[2] if len(sys.argv) > 2 else os.path.join(DIR, 'cutstrip.bin')
d = open(src, 'rb').read(); u32 = lambda o, n: struct.unpack_from('<%dI' % n, d, o)
look = open(os.path.join(HERE, '..', 'source', 'look.h'), encoding='utf-8').read()

def strips(t):      # t: 면마다 모서리 셋 (열쇠, 번호)
    edge = {}      # a→b 변을 가진 면들: (면, 맞은편 모서리)
    for f, c in enumerate(t):
        for k in range(3): edge.setdefault((c[k][0], c[(k + 1) % 3][0]), []).append((f, c[(k + 2) % 3]))
    near = [sum(len(edge.get((c[(k + 1) % 3][0], c[k][0]), ())) for k in range(3)) for c in t]
    used = bytearray(len(t)); out = []
    def grow(run, taken, tail):      # 끝에서 이어 나간다
        while True:
            a, b = run[-2], run[-1]
            if (len(run) + tail) & 1: a, b = b, a
            best = None
            for f, c in edge.get((a[0], b[0]), ()):
                if not used[f] and f not in taken and (best is None or near[f] < near[best[0]]): best = (f, c)
            if not best: return
            taken.add(best[0]); run.append(best[1])
    heap = [(near[f], f) for f in range(len(t))]; heapq.heapify(heap)
    while heap:
        n, f = heapq.heappop(heap)
        if used[f]: continue
        if n != near[f]: heapq.heappush(heap, (near[f], f)); continue
        best = None
        for r in range(3):
            c = t[f]; taken = {f}; run = [c[r], c[(r + 1) % 3], c[(r + 2) % 3]]; grow(run, taken, 0)
            # 앞쪽으로도 잇는다: 거꾸로 놓고 잇되, 첫 면의 도는 쪽이 맞도록 앞에 붙는 수가 짝수일 때만 그대로 둔다
            back = [run[2], run[1], run[0]]; bt = set(taken); n0 = len(back)
            while True:
                a, b = back[-2], back[-1]      # 앞에 새 점 p 를 붙이면 면은 (p, b, a) 또는 (b, p, a): 붙인 수의 홀짝으로 정해진다
                odd = (len(back) - n0) % 2 == 0      # 이번에 붙는 면은 첫 면과 반대 차례
                e = (a, b) if odd else (b, a)
                g = None
                for q, o in edge.get((e[0][0], e[1][0]), ()):
                    if not used[q] and q not in bt and (g is None or near[q] < near[g[0]]): g = (q, o)
                if not g: break
                bt.add(g[0]); back.append(g[1])
            add = back[3:]
            if len(add) & 1: add = add[:-1]
            full = add[::-1] + run
            if best is None or len(full) > len(best): best = full
        for k in range(len(best) - 2):
            a, b, c = best[k], best[k + 1], best[k + 2]
            if k & 1: a, b = b, a
            hit = [q for q, o in edge[(a[0], b[0])] if o[0] == c[0] and not used[q]]
            assert hit, '띠가 면과 맞지 않는다'
            q = hit[0]; used[q] = 1
            for m in range(3):
                for o, _ in edge.get((t[q][(m + 1) % 3][0], t[q][m][0]), ()):
                    if not used[o]: near[o] -= 1; heapq.heappush(heap, (near[o], o))
        out.append([c[1] for c in best])
    assert all(used)
    return out

styles = int(re.search(r'#define\s+LOOK_HAIRS\s+(\d+)', look).group(1))
tab, body, at, tri, pts = [], [], 8 + styles * 3 * 12, 0, 0
for i in range(styles * 3):
    o = u32(24 + i * 4, 1)[0]; nv, nt, _, to, np = u32(o, 5); c = struct.unpack_from('<' + 'Hhh' * (nt * 3), d, to); cnt = [0] * 4; idx = []; f0 = 0
    for p in range(np):
        n = u32(o + 20 + p * (12 + 64), 1)[0]
        t = [[((c[(f * 3 + k) * 3], c[(f * 3 + k) * 3 + 1], c[(f * 3 + k) * 3 + 2]), f * 3 + k) for k in range(3)] for f in range(f0, f0 + n)]
        for s in strips(t): idx += [s[0] | 0x8000] + s[1:]; cnt[p] += len(s)
        f0 += n
    assert nt * 3 < 0x8000
    tab.append(struct.pack('<I4H', at, *cnt)); b = struct.pack('<%dH' % len(idx), *idx); b += b'\0' * (-len(b) % 4); body.append(b); at += len(b); tri += nt; pts += len(idx)
open(dst, 'wb').write(b'CTST' + struct.pack('<I', len(d)) + b''.join(tab) + b''.join(body))
print('모델 %d개: 면 %d, 낱개 점 %d → 띠 점 %d, %d바이트' % (styles * 3, tri, tri * 3, pts, at))
