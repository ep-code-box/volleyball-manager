# volleyball-manager (스파이크 매니저)

> 코딩 에이전트(Codex, Claude Code 등) 공통 안내. Claude Code는 `CLAUDE.md` 가 이 파일을 불러온다.

여자배구 감독 시뮬레이션. 실기 확인은 **NDS 롬**(`nds/`)으로 한다. Godot(`scenes/`, `scripts/`)은 초기 프로토타입.

## 먼저 읽을 문서
- `docs/GAME_DESIGN.md` — 게임 방향, 루프, 스토리 모드 설계, 진행 상황
- `docs/STORY_SPEC.md` — **스토리 모드 개발 규격** (대본 문법, 화면 한계, 이름 규칙, 데이터 규격, 확인 절차)
- `docs/ART_PIPELINE.md` — 선수 스프라이트(Mixamo + Blender 렌더), 팔레트 번호 규칙
- `docs/POSE_CATALOG.md` — **엔진이 부르는 자세 × 방향 목록** (스프라이트를 새로 뽑기 전 기준)
- `nds/README.md` — 빌드·조작·소스 구조
- 이 파일(`AGENTS.md`)은 Codex 등 다른 에이전트도 읽는다. 규칙을 바꾸면 여기를 고친다

## 규칙
- 사용자와의 대화·문서·주석은 한국어
- 빌드: `cd nds && make` (대본을 고쳤으면 `make story && make`, 스프라이트는 `python3 tools/mksprite.py` — Blender 필요)
- 자동 생성 파일은 손으로 고치지 않는다: `source/story_data.*`, `source/font_data.c`, `source/sprite_data.*`
- `nds/mixamo/` (Mixamo 원본 FBX)는 재배포 금지라 저장소에 넣지 않는다. 목록은 `nds/mixamo.md`
- 실존 인물·팀·방송 프로그램 이름을 쓰지 않는다 (모티브만, 이름·외모는 창작)
- 화면에 보이는 것은 에뮬레이터나 실기로 확인한 뒤 "됐다"고 말한다
- 실기 전송: 안드로이드 휴대기 primitive ftpd, 익명 FTP 포트 12345, `ROMs/Nintendo DS/스파이크 매니저.nds`. 덮어쓰기가 파일을 자르지 않으므로 지우고 올린 뒤 크기 대조
- 스프라이트 그림을 바꾸면 보내기 전에: ① 지저분한 선·점·후광·잘림·색 오분류를 68프레임 확대 시트로 확인 ② 손 위치(공 닿는 점)를 새 그림에서 다시 재고 에뮬레이터에서 공이 손에 붙는지 ③ 네트 앞 선수 팔이 네트를 뚫어 보이지 않는지 ④ 그다음 커밋·실기 전송
