#!/usr/bin/env python3
"""스토리 대본(story/*.txt) → source/story_data.c / story_data.h
   python3 tools/mkstory.py      (문법은 story/ep1.txt 머리말 참고)"""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FILES = [f"story/ep{i}.txt" for i in range(1, 9) if os.path.exists(os.path.join(ROOT, f"story/ep{i}.txt"))]

OPS = ["SAY", "BG", "TITLE", "SHOW", "HIDE", "CHOICE", "OPT", "JUMP", "IF", "HUB", "MATCH", "END", "RETURN", "DO", "EMO", "EPISODE", "OPP", "ENDING"]
BGS = {"black": "BG_BLACK", "gym": "BG_GYM", "office": "BG_OFFICE", "locker": "BG_LOCKER", "court": "BG_COURT", "night": "BG_NIGHT"}
SIDES = {"L": 0, "R": 1, "C": 2, "X": 3, "all": 255}
# 표정 이름 → (스프라이트 프레임, 얼굴 컷 표정)
EXPR = {"기본": ("FR_IDLE0", "PE_NEUTRAL"), "웃음": ("FR_CHEER1", "PE_SMILE"), "신남": ("FR_CHEER2", "PE_SMILE"),
        "기쁨": ("FR_CHEER0", "PE_SMILE"), "슬픔": ("FR_SAD1", "PE_SAD"), "좌절": ("FR_SAD0", "PE_SAD"),
        "결의": ("FR_READY0", "PE_FIERCE"), "놀람": ("FR_DIGHIGH0", "PE_SURPRISE"), "진지": ("FR_IDLE1", "PE_NEUTRAL"),
        "화남": ("FR_READY1", "PE_ANGRY"), "토스": ("FR_SET1", "PE_FIERCE"), "서브": ("FR_FTOSS", "PE_FIERCE"),
        "리시브": ("FR_PASS1", "PE_FIERCE"), "스파이크": ("FR_HIT", "PE_FIERCE"), "블로킹": ("FR_BLOCK1", "PE_FIERCE"),
        "달리기": ("FR_RUN2", "PE_NEUTRAL")}
ATTRS = ["서브파워", "서브정확", "리시브", "토스", "스파이크", "테크닉", "블로킹", "리딩", "디그", "점프", "스피드",
         "체력", "판단", "클러치", "안정성"]
OPPS = {"hanbit": "OPP_HANBIT", "pro": "OPP_PRO", "haegang": "OPP_HAEGANG", "pnk2": "OPP_PNK2", "hanbit2": "OPP_HANBIT2",
        "steel": "OPP_STEEL", "grn": "OPP_GRN"}
RECRUITS = ["차서연", "문지아", "강해솔", "백하윤"]   # data.c build_recruit 순서
EFF = {"conf": 0, "stat": 1, "fatigue": 2, "flag": 3, "join": 4}


def cstr(s):
    s = s.replace("\\", "\\\\").replace('"', '\\"').replace(chr(1), "\\001")
    return '"' + s + '"'


class Err(Exception):
    pass


def main():
    chars, char_idx, flags = [], {}, []
    portraits = {}   # 인물 번호 → 초상 파일 이름
    tags = []        # 대사 안 표정 전환 (글자 위치, 프레임, 표정)
    conds = {}       # 면담 라벨 → (열리는 화, 플래그)
    ops, effs, labels, fixups = [], [], {}, []   # fixups: (op index, field, label, 줄)

    def flag_id(n):
        if n not in flags:
            flags.append(n)
        return flags.index(n)

    def who(n, ln):
        if n == "all":
            return 255
        if n not in char_idx:
            raise Err(f"{ln}: 모르는 인물 '{n}' (@char 로 먼저 정의)")
        return char_idx[n]

    def parse_effects(parts, ln):
        start = len(effs)
        for e in parts:
            e = e.strip()
            if not e:
                continue
            w = e.split()
            k = w[0]
            if k not in EFF:
                raise Err(f"{ln}: 모르는 효과 '{e}'")
            if k == "conf":
                effs.append((0, who(w[1], ln), 0, round(float(w[2]) * 100)))
            elif k == "stat":
                if w[2] not in ATTRS:
                    raise Err(f"{ln}: 모르는 능력치 '{w[2]}'")
                effs.append((1, who(w[1], ln), ATTRS.index(w[2]), int(w[3])))
            elif k == "fatigue":
                effs.append((2, who(w[1], ln), 0, int(w[2])))
            elif k == "flag":
                effs.append((3, 0, flag_id(w[1]), 1))
            elif k == "join":   # join 이름 명단번호: 그 자리 선수가 떠나고 새 선수가 들어온다
                if w[1] not in RECRUITS:
                    raise Err(f"{ln}: 모르는 영입 선수 '{w[1]}' ({' '.join(RECRUITS)})")
                effs.append((4, RECRUITS.index(w[1]), int(w[2]), 0))
        return start, len(effs) - start

    def op(name, a=0, b=0, c=0, d=0, e=0, s=None, s2=None):
        ops.append([name, a, b, c, d, e, s, s2])
        return len(ops) - 1

    for fn in FILES:
        lines = open(os.path.join(ROOT, fn), encoding="utf-8").read().split("\n")
        i = 0
        while i < len(lines):
            raw = lines[i]
            ln = f"{fn}:{i + 1}"
            line = raw.strip()
            i += 1
            if not line or line.startswith("#"):
                continue
            if line.startswith("@"):
                m = re.match(r"@(\w+)\s*(.*)", line)
                cmd, rest = m.group(1), m.group(2).strip()
                if cmd == "char":
                    name, spec = [x.strip() for x in rest.split("=")]
                    w = spec.split()
                    kind = {"coach": -1, "staff": -2, "ours": 0, "opp": 1}[w[0]]
                    char_idx[name] = len(chars)
                    chars.append((name, kind, int(w[1]) if len(w) > 1 else 0))
                elif cmd == "portrait":
                    name, key = [x.strip() for x in rest.split("=")]
                    if name not in char_idx:
                        raise Err(f"{ln}: 모르는 인물 '{name}' (@char 먼저)")
                    if not os.path.exists(os.path.join(ROOT, "portraits/raw", key + ".png")):
                        print(f"경고 {ln}: portraits/raw/{key}.png 가 아직 없다 → {name}은 스프라이트로 나온다")
                        continue
                    portraits[char_idx[name]] = key
                elif cmd == "label":   # 면담은 "talk_이름_번호 | 화 [플래그]": 그 화부터, 플래그가 켜져 있을 때만 열린다
                    rest, _, cond = [x.strip() for x in rest.partition("|")]
                    if cond:
                        w = cond.split()
                        conds[rest] = (int(w[0]), flag_id(w[1]) if len(w) > 1 else 255)
                    if rest in labels:
                        raise Err(f"{ln}: 라벨 중복 '{rest}'")
                    labels[rest] = len(ops)
                elif cmd == "bg":
                    op("BG", s=BGS[rest])
                elif cmd == "title":
                    t1, _, t2 = rest.partition("|")
                    op("TITLE", s=t1.strip(), s2=t2.strip())
                elif cmd == "show":
                    w = rest.split()
                    if len(w) > 2 and w[2] not in EXPR:
                        raise Err(f"{ln}: 모르는 표정 '{w[2]}'")
                    op("SHOW", SIDES[w[0]], who(w[1], ln), s=EXPR[w[2]] if len(w) > 2 else EXPR["기본"])
                elif cmd == "emo":
                    w = rest.split()
                    if len(w) != 2 or w[1] not in EXPR:
                        raise Err(f"{ln}: @emo 인물 표정 (표정: {' '.join(EXPR)})")
                    op("EMO", who(w[0], ln), s=EXPR[w[1]])
                elif cmd == "hide":
                    op("HIDE", SIDES[rest])
                elif cmd == "goto":
                    fixups.append((op("JUMP"), 3, rest, ln))
                elif cmd == "if":
                    f, _, lab = rest.partition("->")
                    fixups.append((op("IF", flag_id(f.strip())), 3, lab.strip(), ln))
                elif cmd == "hub":
                    n, _, lab = rest.partition("->")
                    fixups.append((op("HUB", int(n)), 3, lab.strip(), ln))
                elif cmd == "match":
                    o, _, labs = rest.partition("->")
                    win, lose = [x.strip() for x in labs.split(",")]
                    k = op("MATCH", s=OPPS[o.strip()])
                    fixups.append((k, 3, win, ln))
                    fixups.append((k, 4, lose, ln))
                elif cmd == "episode":   # 화 시작: 번호|제목. 여기서 저장된다
                    n, _, t = rest.partition("|")
                    op("EPISODE", int(n), s=t.strip())
                elif cmd == "opp":       # 다음 상대를 정한다 (훈련 캠프의 분석 대상)
                    if rest not in OPPS:
                        raise Err(f"{ln}: 모르는 상대 '{rest}'")
                    op("OPP", s=OPPS[rest])
                elif cmd == "ending":    # 엔딩 번호|이름 → 기록하고 타이틀로
                    n, _, t = rest.partition("|")
                    op("ENDING", int(n), s=t.strip())
                elif cmd == "end":
                    op("END")
                elif cmd == "return":
                    op("RETURN")
                elif cmd == "do":
                    st, n = parse_effects(rest.split(";"), ln)
                    op("DO", n, d=st)
                elif cmd == "choice":
                    opts = []
                    while i < len(lines) and lines[i].strip().startswith(">"):
                        opts.append((lines[i].strip()[1:].strip(), f"{fn}:{i + 1}"))
                        i += 1
                    if not opts:
                        raise Err(f"{ln}: 선택지가 없다")
                    op("CHOICE", len(opts), s=rest)
                    first_opt = len(ops)
                    for text, oln in opts:
                        parts = text.split(";")
                        head = parts[0]
                        lab = None
                        if "->" in head:
                            head, _, lab = head.partition("->")
                            lab = lab.strip()
                        st, n = parse_effects(parts[1:], oln)
                        k = op("OPT", n, d=st, s=head.strip())
                        if lab:
                            fixups.append((k, 3, lab, oln))
                        else:
                            ops[k][3] = -1   # 선택지 묶음 다음으로
                    after = len(ops)
                    for k in range(first_opt, after):
                        if ops[k][3] == -1:
                            ops[k][3] = after
                else:
                    raise Err(f"{ln}: 모르는 명령 @{cmd}")
                continue
            m = re.match(r"^([^:\[\]]*?)\s*(?:\[(\S+)\])?\s*:\s*(.*)$", line)
            if not m:
                raise Err(f"{ln}: 해석할 수 없는 줄: {line}")
            name, expr, text = m.group(1).strip(), m.group(2), m.group(3).strip()
            spk = who(name, ln) if name else 255
            if expr and expr not in EXPR:
                raise Err(f"{ln}: 모르는 표정 '{expr}'")
            start = len(tags)
            clean, pos = "", 0
            for part in re.split(r"(\{[^}]*\})", text):
                m2 = re.fullmatch(r"\{([^}]*)\}", part)
                if m2:
                    if m2.group(1) not in EXPR:
                        raise Err(f"{ln}: 모르는 표정 '{{{m2.group(1)}}}'")
                    tags.append((pos, EXPR[m2.group(1)]))
                else:
                    clean += part
                    pos += len(part)
            op("SAY", spk, c=start, d=len(tags) - start, s=clean, s2=EXPR[expr] if expr else None)

    for k, field, lab, ln in fixups:
        if lab not in labels:
            raise Err(f"{ln}: 없는 라벨 '{lab}'")
        ops[k][field] = labels[lab]

    talks = []
    for lab, idx in labels.items():
        m = re.match(r"talk_(.+)_(\d+)$", lab)
        if m:
            talks.append((char_idx[m.group(1)], int(m.group(2)), idx) + conds.get(lab, (1, 255)))
    talks.sort()

    h = ["// 자동 생성: tools/mkstory.py (story/*.txt)", "#pragma once", "#include <stdint.h>", "",
         "enum { " + ", ".join("SO_" + o for o in OPS) + " };",
         "// op, a, b, c(대상 라벨), d, e: 명령마다 뜻이 다르다 (story.c 참고)",
         "typedef struct { uint8_t op, a, b; int16_t c, d, e; const char *s; uint8_t f, g; } SOp;   // f 스프라이트 프레임, g 얼굴 컷 표정",
         "typedef struct { uint8_t kind, who, attr; int16_t val; } SEff;   // kind 0 자신감(x100) 1 능력치 2 피로 3 플래그 4 영입(who 선수, attr 명단 번호)",
         "typedef struct { const char *name; int8_t kind, idx, portrait; } SChar;   // kind -1 감독 -2 스태프 0 우리 1 상대, portrait -1 없음",
         "typedef struct { uint8_t chr, n; int16_t op; uint8_t ep, flag; } STalk;   // ep 화부터, flag 가 켜져 있을 때 (255 = 늘)",
         "typedef struct { uint8_t pos, f, g; } STag;   // 대사의 pos 번째 글자가 나올 때 표정 전환",
         "extern const STag STORY_TAGS[];",
         "extern const SOp STORY_OPS[];", "extern const SEff STORY_EFFS[];", "extern const SChar STORY_CHARS[];",
         "extern const char *const STORY_FLAGS[];", "extern const STalk STORY_TALKS[];",
         f"#define STORY_NOPS {len(ops)}", f"#define STORY_NCHARS {len(chars)}", f"#define STORY_NFLAGS {len(flags)}",
         f"#define STORY_NTALKS {len(talks)}", f"#define STORY_START {labels.get('start', 0)}"]
    if len(flags) > 128:
        raise Err(f"플래그가 128개를 넘었다 ({len(flags)})")
    h.append(f"#define SFLAG_BRAIN {flags.index('분석가') if '분석가' in flags else 127}   // 분석가: 상대 분석이 한 주에 둘")
    h.append(f"#define SFLAG_CHAMP {flags.index('우승') if '우승' in flags else 126}")
    for i, f in enumerate(flags):
        h.append(f"#define SFLAG_{i} {i}   // {f}")
    c = ["// 자동 생성: tools/mkstory.py (story/*.txt)", '#include "story_data.h"', '#include "sprite_data.h"', '#include "portrait_data.h"',
         '#include "view.h"', '#include "common.h"', "", "const SOp STORY_OPS[] = {"]
    for o in ops:
        name, a, b, cc, d, e, s, s2 = o
        if name in ("BG", "MATCH", "OPP"):
            # 열거형 이름은 a 에 넣는다
            c.append(f"    {{SO_{name}, {s}, 0, {cc}, {d}, {e}, 0, 0}},")
        elif name in ("SHOW", "EMO"):
            c.append(f"    {{SO_{name}, {a}, {b}, 0, 0, 0, 0, {s[0]}, {s[1]}}},")
        elif name == "SAY":
            c.append(f"    {{SO_{name}, {a}, {1 if s2 else 0}, {cc}, {d}, 0, {cstr(s)}, {s2[0] if s2 else 0}, {s2[1] if s2 else 0}}},")
        elif name == "TITLE":
            c.append(f"    {{SO_{name}, 0, 0, 0, 0, 0, {cstr(s + chr(1) + s2)}, 0}},")
        else:
            c.append(f"    {{SO_{name}, {a}, {b}, {cc}, {d}, {e}, {cstr(s) if s else 0}, 0}},")
    c.append("};")
    c.append("const STag STORY_TAGS[] = {" + "".join(f"{{{p_}, {e[0]}, {e[1]}}}, " for p_, e in tags) + "{0, 0, 0}};")
    c.append("const SEff STORY_EFFS[] = {" + "".join(f"{{{k}, {w}, {at}, {v}}}, " for k, w, at, v in effs) + "{0, 0, 0, 0}};")
    c.append("const SChar STORY_CHARS[] = {" + "".join(f"{{{cstr(n)}, {k}, {ix}, {('PTC_' + portraits[i].upper()) if i in portraits else -1}}}, " for i, (n, k, ix) in enumerate(chars)) + "};")
    c.append("const char *const STORY_FLAGS[] = {" + "".join(cstr(f) + ", " for f in flags) + "0};")
    c.append("const STalk STORY_TALKS[] = {" + "".join(f"{{{ch}, {n}, {ix}, {ep}, {fl}}}, " for ch, n, ix, ep, fl in talks) + "{0, 0, 0}};")
    open(os.path.join(ROOT, "source/story_data.h"), "w").write("\n".join(h) + "\n")
    open(os.path.join(ROOT, "source/story_data.c"), "w").write("\n".join(c) + "\n")
    print(f"대본: 명령 {len(ops)}개, 인물 {len(chars)}명, 플래그 {len(flags)}개, 면담 {len(talks)}개")


if __name__ == "__main__":
    try:
        main()
    except Err as e:
        sys.exit("대본 오류 " + str(e))
