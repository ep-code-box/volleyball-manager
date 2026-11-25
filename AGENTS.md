# volleyball-manager (스파이크 매니저)

> 코딩 에이전트(Codex, Claude Code 등) 공통 안내. Claude Code는 `CLAUDE.md` 가 이 파일을 불러온다.

여자배구 감독 시뮬레이션. 게임 코드는 `nds/source/`(C) 하나이고 **NDS 롬과 PC(Godot) 판이 같은 코드**를 쓴다. 실기 확인은 NDS 롬으로 한다.
PC 판: `native/`(libnds 대역 `shim/nds.h`, 소프트웨어 3D `r3d_host.c`, 본체 `host.c`, Godot 연결 `gdext.c`)을 `make -C native` 하면 `bin/libspike.dylib` → Godot `scenes/spike.tscn` 이 불러 돌린다. `scenes/main.tscn`·`scripts/` 의 GDScript 엔진은 예전 프로토타입(고치지 않음).

## 먼저 읽을 문서 (한 가지 사실은 한 문서에만 — 겹치면 아래 표의 담당 문서가 기준)
| 문서 | 맡는 것 |
|---|---|
| `docs/GAME_DESIGN.md` | 게임 방향, 루프, 스토리 모드 설계 |
| `docs/STORY_SPEC.md` | 스토리 대본 문법·화면 한계·이름 규칙·데이터 규격 |
| `docs/POSE_CATALOG.md` | 엔진이 부르는 자세 × 방향 목록 |
| `docs/SPRITE_SPEC.md` | **선수 스프라이트 규격·제약·검사·작업 분담** (몸 크기는 뼈 길이로, 색 번호표, 수위) |
| `docs/STYLE_GUIDE.md` | **화풍 연동**: 캐릭터 화풍이 바뀌면 UI 틀·로고·타이틀·배경 같이 맞추기, 색 토큰 |
| `docs/UI_DESIGN.md` | 화면 배치·UX 컴포넌트·**팔레트 칸 배정** |
| `docs/ART_PIPELINE.md` | 그림 도구와 만드는 법 (생성 → 변환 명령), 지나온 방법 기록 |
| `docs/VOLLEYBALL_RESEARCH.md`·`IMPROVEMENTS.md` | 조사 메모·개선 후보 |
| `README.md` / `nds/README.md` | 실행·빌드·조작·코드 구조 |
- 이 파일(`AGENTS.md`)은 Codex 등 다른 에이전트도 읽는다. 규칙을 바꾸면 여기를 고친다

## 규칙
- 사용자와의 대화·문서·주석은 한국어
- 빌드: `cd nds && make` (대본을 고쳤으면 `make story && make`, 스프라이트는 `python3 tools/mksprite.py` — Blender 필요)
- 자동 생성 파일은 손으로 고치지 않는다: `source/story_data.*`, `source/font_data.c`, `source/sprite_data.*`
- `nds/mixamo/` (Mixamo 원본 FBX)는 재배포 금지라 저장소에 넣지 않는다. 목록은 `nds/mixamo.md`
- 실존 인물·팀·방송 프로그램 이름을 쓰지 않는다 (모티브만, 이름·외모는 창작)
- 화면에 보이는 것은 에뮬레이터나 실기로 확인한 뒤 "됐다"고 말한다
- 실기 전송: 안드로이드 휴대기 primitive ftpd, 익명 FTP 포트 12345, `ROMs/Nintendo DS/스파이크 매니저.nds`. 덮어쓰기가 파일을 자르지 않으므로 지우고 올린 뒤 크기 대조
- 두 판 동기화: 게임 내용은 `nds/source/` 만 고친다. 하드웨어를 직접 만지는 코드는 `main.c`·`r3d.c`(NDS)와 `native/`(PC)에만 두고, 한 프레임 흐름은 `game.c` 에 둔다. 새 libnds 함수를 쓰면 `native/shim/nds.h` 에도 대역을 넣는다. 고친 뒤 `make`(NDS)와 `make -C native`(PC) 둘 다 빌드되는지 확인
- 스프라이트 그림을 바꾸면 보내기 전에: ① 지저분한 선·점·후광·잘림·색 오분류를 68프레임 확대 시트로 확인 ② 손 위치(공 닿는 점)를 새 그림에서 다시 재고 에뮬레이터에서 공이 손에 붙는지 ③ 네트 앞 선수 팔이 네트를 뚫어 보이지 않는지 ④ 그다음 커밋·실기 전송
