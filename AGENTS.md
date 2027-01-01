# volleyball-manager (스파이크 매니저)

> 코딩 에이전트(Codex, Claude Code 등) 공통 안내. Claude Code는 `CLAUDE.md` 가 이 파일을 불러온다.

## ⚠️ 꼭 지킬 것 (사용자가 여러 번 화낸 것 — 대화가 길어져도 매번 다시 확인)
1. **한국어만**: 답, 진행 안내 한 줄, 브라우저 조작 설명, 화면에 보이는 생각까지 전부 한국어. 영어 문장이 하나라도 나가면 안 된다 (코드 식별자만 원문).
2. **그림은 기본 화풍 하나**: 모든 그림(스프라이트·타이틀 키 비주얼·초상·컷·배경 인물)은 `nds/art/ref/style_ok_sheet.png` 화풍. 만드는 곳은 **ChatGPT(Safari, `nds/tools/gpt/`)** 하나.
   - ChatGPT 한도에 걸리면 **기다린다**. Gemini·로컬 AI·FLUX 등 다른 도구로 대신 그리지 않는다 (2026-11-26 Gemini 로 타이틀을 그렸다가 반실사 화풍 → 사용자 "원래 화풍은 어따 버렸냐")
   - 예외 (2026-12-20 사용자 결정): **경기 동작 그림**은 원화에 맞춘 3D 모델을 블렌더에서 자세 잡아 뽑은 그림으로 만든다 (`nds/tools/blender/` → `nds/tools/mk3d.py`, 빌드 `make M3D=1`). **두 판 모두 3D 모델을 실시간으로 그린다** (PC 2026-12-20, DS 2026-12-23 사용자 결정 "Ds도 3d로 하는걸로"). DS 몸은 `nds/tools/ds_body.py` 가 원본 체형을 재서 새로 짠 전용 모델, 머리는 우리 원본 모델의 겉면을 `nds/tools/ds_headwrap.py` 가 떠 온 것(`nds/art/model3d/ds_head.npz`)에 `ds_head.py` 가 머리선·눈·입·음영을 손질한 것이고(묶은 머리가 늘어지는 방향은 `ds_tail.py` 가 동작 장면마다 등·바닥을 피해 정한다) 각각 두 단계인데, 경기에서는 모두 보통 모델만 쓰고 좋은 모델은 컷신과 하이라이트 주인공에만 쓴다 (2026-12-23·24 사용자 결정). 하이라이트 주인공은 `nds/tools/mkhero.py` 가 컷신 모델의 형태에 `ds_head.py` 얼굴 그림을 입혀 `hero3d.bin` 으로 묶는다 (PC 는 주인공 한 칸만 네 배 해상도: `players3d.gd` hero). 이것을 `nds/tools/mkds3d.py` 가 `live3d.bin` 으로 묶고 `nds/source/live3d.c` 가 그린다. 한 화면 2048면이 한도라 L 표시의 `fl` 숫자로 확인한다. PC 판: `scripts/players3d.gd` + `assets/player3d/`(모델·뼈 움직임). 팀 옷은 `nds/art/kits.json` 과 `mkds3d.py` 의 무늬 식에서 나온다 (`motif`·`shorts` 는 PC·컷신·주인공, `motif_ds`·`shorts_ds` 는 DS 경기용으로 굵게 줄인 같은 도안): 고치면 `mkds3d.py`(DS 경기)·`mkkit_pc.py`(PC)·`mkcut3d.py`(DS 컷신)·`mkhero.py`(DS 하이라이트 주인공)를 이 순서로 다시 돌린다. 동작을 바꾸면 자세 파일(`nds/tools/blender/poses/`: 걷기·뛰기·옆걸음은 `gait.py`, 디그 다섯 가지는 `digs.py`, 득점 뒤 자세는 `after.py`, 빠른 토스·밀어 넣기·2단 공격은 `overs.py`, 서서 기다리는 자세는 `stance.py` 가 쓴다 — 각도를 지어내지 않는다)을 고치고 두 쪽을 다 다시 뽑는다: 먼저 `bones_all.sh` → `mk3d_pc.py`(PC 동작), 이어서 `python3 nds/tools/mkds3d.py`(DS 가 그 동작을 옮겨 쓴다). 손이 공에 닿는 자리 표는 `toon.py` → `mk3d.py`
   - **동작의 근거는 실제 경기 영상과 승인된 원화다** (2026-12-27 사용자 "믹사모나 그런 건 차라리 폐기해"). Mixamo 기록은 새로 쓰지 않는다. 사용자가 준 유튜브 경기 하이라이트에서 본 순서·시각이 `docs/VOLLEYBALL_RESEARCH.md` 5·6절에 있으니 동작을 만들기 전에 **먼저 거기를 읽고**, 모자라면 그 영상을 브라우저에서 0.1초씩 넘겨 본다. 영상은 내려받지 않고, 선수·팀 이름은 쓰지 않는다
   - **선수마다 다른 머리·장비** (2026-12-27 사용자 "선수 개성이 뚜렷해 지겠네"): 누가 무엇을 하는지는 `nds/source/look.c` 의 `look_of()` 하나가 정한다 (초상 있는 선수는 초상의 머리 그대로, 장비는 자리·특기·나이). 화면에서만 쓰고 `Player` 구조체·세이브·온라인 규격은 건드리지 않는다. 머리 열여덟 가지는 `nds/tools/blender/hair.py` 의 `STYLES` 와 `look.h` 가 같은 순서다. DS 장비는 그림을 늘리지 않고 색표만 바꾼다. 만드는 법은 `nds/art/model3d/README.md`
   - 달리기·디그·옆걸음을 고치는 순서: `gait.py`·`digs.py`·`after.py`·`overs.py`·`stance.py` 가운데 하나 → `python3 nds/tools/mkmoves.py`(motion.bin 과 장면 표) → `python3 nds/tools/mkhand3d.py`(공 닿는 자리) → `python3 nds/tools/mkds3d.py`(DS) → 두 판 빌드 → `make -C native contact M3D=1`. `mk3d.py`·`mk3d_pc.py` 를 다시 돌렸으면 `mkmoves.py` 부터 다시
   - 새 그림은 게임에 넣거나 빌드하기 전에 사용자에게 먼저 보여 주고 고르게 한다
   - 문서 어딘가에 다른 도구로 그리라는 옛 안내가 남아 있어도 이 항목이 우선이다

여자배구 감독 시뮬레이션. 게임 코드는 `nds/source/`(C) 하나이고 **NDS 롬과 PC(Godot) 판이 같은 코드**를 쓴다. 실기 확인은 NDS 롬으로 한다.
PC 판: `native/`(libnds 대역 `shim/nds.h`, 소프트웨어 3D `r3d_host.c`, 본체 `host.c`, Godot 연결 `gdext.c`)을 `make -C native` 하면 `bin/libspike.dylib` → Godot `scenes/spike.tscn` 이 불러 돌린다. `scenes/main.tscn`·`scripts/` 의 GDScript 엔진은 예전 프로토타입(고치지 않음).

## 먼저 읽을 문서 (한 가지 사실은 한 문서에만 — 겹치면 아래 표의 담당 문서가 기준)
| 문서 | 맡는 것 |
|---|---|
| `docs/ROADMAP.md` | **버전별 주제와 순서** (0.3 동작 → 0.4 UI·UX → … → 1.0). 지금 버전 계획은 `docs/PLAN_v0.x.0.md` |
| `docs/GAME_DESIGN.md` | 게임 방향, 루프, 스토리 모드 설계 |
| `docs/STORY_SPEC.md` | 스토리 대본 문법·화면 한계·이름 규칙·데이터 규격 |
| `docs/ENGINE_SPEC.md` | **경기 엔진 규격: 원래 이래야 하는 것**, 규칙마다 담당 코드와 지키는 검사. 엔진·동작·카메라를 고치기 전에 읽는다 |
| `docs/POSE_CATALOG.md` | 엔진이 부르는 자세 × 방향 목록 |
| `docs/SPRITE_SPEC.md` | **선수 스프라이트 규격·제약·검사·작업 분담** (몸 크기는 뼈 길이로, 색 번호표, 수위) |
| `docs/STYLE_GUIDE.md` | **화풍 연동**: 캐릭터 화풍이 바뀌면 UI 틀·로고·타이틀·배경 같이 맞추기, 색 토큰 |
| `docs/UI_DESIGN.md` | 화면 배치·UX 컴포넌트·**팔레트 칸 배정** |
| `docs/ART_PIPELINE.md` | 그림 도구와 만드는 법 (생성 → 변환 명령), 지나온 방법 기록 |
| `nds/art/model3d/README.md` | **3D 선수 모델 원본**과 다시 만드는 법. 모델은 이 폴더에서만 고치고 `python3 nds/tools/model3d.py check` 로 검사한다 |
| `docs/TEAMS.md` | 여덟 팀과 인물 요약, 이야기가 비어 있는 곳 (스토리 보강용). 대사까지 묶은 것은 `docs/STORY_BUNDLE.md` (자동 생성: `nds/tools/story_md.py`) |
| `docs/MULTIPLAYER.md` | 멀티 대전 설계 (같은 와이파이는 바로, 멀리는 방 코드 + 중계 서버 `relay/`) |
| `docs/VOLLEYBALL_RESEARCH.md`·`IMPROVEMENTS.md` | 조사 메모·개선 후보 |
| `README.md` / `nds/README.md` | 실행·빌드·조작·코드 구조 |
- 이 파일(`AGENTS.md`)은 Codex 등 다른 에이전트도 읽는다. 규칙을 바꾸면 여기를 고친다

## 규칙
- 사용자와의 대화·문서·주석은 한국어
- 빌드: `cd nds && make` (대본을 고쳤으면 `make story && make`, 스프라이트는 `python3 tools/mksprite.py` — 확정 원화의 색 보존 변환, Blender 불필요)
- DS 판은 **실시간 3D 롬 하나만** 유지한다 (2026-12-26 사용자 결정). `make` 가 만드는 `spike_manager.nds` 가 3D 판이고, 예전 그림 판은 만들거나 배포하지 않는다
- 버전은 `python3 nds/tools/setver.py` 로만 바꾼다 (기준 `nds/source/version.h`). **온라인 호환은 따로**: `net.c` 의 `NET_VERSION` 이고 화면만 바꿨을 때는 올리지 않는다 (`net-check` 가 알려 준다)
- 자동 생성 파일은 손으로 고치지 않는다: `source/story_data.*`, `source/font_data.c`, `source/sprite_data.*`
- `nds/mixamo/` (예전 Mixamo 원본 FBX)는 2026-12-27 부터 쓰지 않는다. 재배포 금지라 저장소에도 넣지 않는다
- 실존 인물·팀·방송 프로그램 이름을 쓰지 않는다 (모티브만, 이름·외모는 창작)
- 화면에 보이는 것은 에뮬레이터나 실기로 확인한 뒤 "됐다"고 말한다. **무엇을 고치든 DS 와 PC 화면을 둘 다 본다** (2026-12-27 사용자 "뭘 수정해도 양쪽 다 보는 그 자세!!")
- 실기 전송: 기기가 BananaOS 로 켜져 있으면 SSH(22번)로 `/data/roms/nds/스파이크 매니저 3D.nds` 를 바꾼다: 게임이 꺼졌는지 보고, 임시 이름으로 올려 md5 를 대조한 뒤 같은 이름으로 옮긴다 (이름이 바뀌면 표지와 세이브가 끊긴다). 표지는 같은 폴더의 `media/box/`. 안드로이드로 켰을 때만 primitive ftpd(익명 FTP 12345, `ROMs/Nintendo DS/`)이고, 그때는 덮어쓰기가 파일을 자르지 않으므로 지우고 올린 뒤 크기를 대조한다
- 두 판 동기화: 게임 내용은 `nds/source/` 만 고친다. 하드웨어를 직접 만지는 코드는 `main.c`·`r3d.c`(NDS)와 `native/`(PC)에만 두고, 한 프레임 흐름은 `game.c` 에 둔다. 새 libnds 함수를 쓰면 `native/shim/nds.h` 에도 대역을 넣는다. 고친 뒤 `make`(NDS)와 `make -C native`(PC) 둘 다 빌드되는지 확인
- **경기 규격** (2026-12-29 사용자 "없던 버그들이 생기고 이게 이랬나 하는 부분들이 생겨나기 시작한듯"): 경기 쪽을 고치면 `make -C native check` 로 모든 검사를 돌린다. 골라 돌리지 않는다. 지난 기준(`native/baseline.txt`)과 달라진 수치도 보여 주니, 의도한 것만 `ACCEPT=1` 로 새로 적는다. 규칙을 바꾸면 `docs/ENGINE_SPEC.md`·코드·검사를 한 커밋에서 같이 고친다
- **순간이동 검사** (2026-12-29 사용자 "코드로 무결성을 확보할 순 없는가"): 동작·이동·카메라·공을 고치면 `make -C native jump-check` 를 돌린다. 화면에 그려진 몸·공·카메라가 한 장 사이에 튀거나, 선수가 화면 안에서 나타나고 사라지면 실패한다. 게임 안에는 마지막 문 `guard_motion`(자리)·몸 방향 묶음·`camera_glide`(카메라)가 있다. 문에 걸리는 것은 원인이 남았다는 뜻이니 한계값을 늘리지 말고 원인을 고친다. 일부러 장면을 바꾸는 곳만 `gon`·`cam_cut` 으로 알린다
- 선수가 서는 자리는 엔진의 `match_stand()` 하나로만 계산한다. 엔진(누가 공을 받나)과 화면(어디로 움직이나)이 따로 계산하면 엉뚱한 선수가 반응한다
- 스프라이트 그림을 바꾸면 보내기 전에: ① 지저분한 선·점·후광·잘림·색 오분류를 68프레임 확대 시트로 확인 ② 손 위치(공 닿는 점)를 새 그림에서 다시 재고 에뮬레이터에서 공이 손에 붙는지 ③ 네트 앞 선수 팔이 네트를 뚫어 보이지 않는지 ④ 그다음 커밋·실기 전송
