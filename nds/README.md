# Spike Manager (가제) — NDS 버전

게임 코드 본체. NDS 홈브루(BlocksDS)로 빌드하고, 같은 `source/` 를 PC(Godot) 판도 그대로 쓴다(`../native/`, `make -C ../native`). 하드웨어 코드는 `main.c`·`r3d.c` 에만, 한 프레임 흐름은 `game.c`.

```bash
cd /Users/lastep/Code/volleyball-manager/nds
make            # spike_manager.nds (선수 그림은 롬 파일 시스템 nitrofs/spr_lz.bin 에서 읽음, 자동 생성)
make SPR_IN_RAM=1   # 롬 파일 시스템을 못 여는 실행기용: 선수 그림을 실행 메모리에 (+0.88MB). 바꿀 땐 make clean 먼저
make font       # 소스에 새 한글을 쓰면 폰트 데이터 재생성 후 make
```

엔진 검증 (맥에서 300경기): `make -C ../native sim`

## 조작

| 입력 | 동작 |
|---|---|
| 터치 | 아래 화면 버튼·지시 카드·작전판 |
| ◀ ▶ + A | 지시 카드 고르기 |
| X·Y·R | 작전판 열기/닫기 (기기마다 X/Y 위치가 달라서 셋 다) |
| 작전판에서 십자키 + A / B | 칸 이동·선택 / 닫기 |
| SELECT | 배속 1x → 2x → 4x |
| START | 세트 스킵 (경기가 끝나면 새 경기) |
| 하단 "컷신" 버튼 | 컷신 켜기/끄기 |
| L + Y | (시험용) 컷신 바로 보기 |
| L 누르는 동안 | (시험용) fps·구간별 처리 시간 |

## 구조

| 파일 | 역할 |
|---|---|
| `source/engine.c` | 매치 엔진: 습관·간파·서브 시그니처·지시 카드·작전판 서브 목표 |
| `source/data.c` | 선수 능력치 계산, 두 팀 데이터, 난수 |
| `source/view.c` | 위 화면 중계: 투영·카메라, 이동·접촉 자세, 공 구면 회전, 실제 장면 리플레이, HUD·컷인 |
| `source/r3d.c` | 3D 하드웨어로 2D 도형 (직교 투영, 그린 순서 = 깊이, 오목 다각형 귀 자르기) |
| `source/gfx.c` | 8bpp 캔버스, Galmuri 한글 출력 |
| `source/game.c` | 한 프레임 흐름 (NDS·PC 공용) |
| `tools/mksprite.py` | 승인 원화 `art/gpt_h0`~`gpt_h3`의 색·선·명암 보존 변환. 현행 수량·영역·캐시는 [스프라이트 규격](../docs/SPRITE_SPEC.md) |
| `source/ui.c` | 아래 화면: 스코어표, 문자중계, 선수 카드, 지시 카드, 작전판, 버튼 |

스프라이트는 **스트리밍**한다. 롬의 `SPR_LZ`를 필요한 프레임만 압축 해제 캐시에 풀고, VRAM B·D의 선수 칸에는 실제 표시 영역만 전송한다. 자세가 바뀐 칸은 수직 귀선 때 교체하고 이전 자세의 잔여 영역은 투명하게 지운다. 저장 크기·행 간격·슬롯 수의 기준은 [스프라이트 규격](../docs/SPRITE_SPEC.md)이다.

화면: 위 = BG0 3D(코트·선수·컷인) + BG2 HUD(앞) + BG3 관중(뒤), 아래 = 8bpp 비트맵.
FPU가 없으므로 반복 계산은 표·캐시로 줄인다. 아래 화면은 바뀔 때만 다시 그린다. 프레임률은 장면·배속·처리량에 따라 달라지며 L 성능 표시로 확인한다. 고정 60fps로 검증된 상태는 아니다.

폰트: Galmuri11 / Galmuri11-Condensed (SIL OFL 1.1).

## 스토리 모드 (1화)

타이틀 → 스토리 모드. 대본은 `story/ep1.txt` (문법은 파일 머리말), 고친 뒤 `make story && make`.

| 화면 | 조작 |
|---|---|
| 대사 | A·터치 다음, B 누르고 있으면 빨리, START 다음 선택지까지 건너뛰기 |
| 선택지 | ▲▼ + A, 터치 |
| 주간 허브 | ▲▼ 선수 선택 → A 능력치(X/Y도 가능), 선수 줄·보기 터치. ◀▶로 행동 메뉴에 초점을 옮긴 뒤 ◀▶ + A 또는 터치: 팀 훈련 / 개별 지도 / 면담 / 상대 분석 / 다음 주. B는 선수·메뉴 초점 전환 |
| 훈련 | ▲▼ 메뉴, ◀▶ 강도, A 시작, B 뒤로. 숨은 재능 능력치는 두 배로 오르고 처음 오를 때 "각성" |
| 스토리 경기 | 지금 중계 화면 그대로. 끝나면 "계속" 버튼(START)으로 이야기로 |
| 일반 대전 | L+START: 타이틀로 |
| 경기 중 | L+X: 해설 끄기·켜기 |

- 관리 화면 상단: 기존 감독 상반신·역할별 다음 상대 비교·실제 팀 피로/자신감·주간 진행. 훈련 선택 중에는 성장 대상·강도·회복 내용으로 바뀐다. 전신 대기 스프라이트는 표시하지 않으며 선수 얼굴은 능력치 화면을 열었을 때 표시한다.
- `make -C native story-hub-check`: 능력치 진입·선택 유지·훈련 취소·휴식 미리보기 검사, `nds/gfx/story_hub/`에 화면 저장.
- `source/story.c`: 대본 실행기(대사·선택지·효과·분기), 허브·훈련·분석·면담, 경기 연결
- `view.c` 무대 모드: 배경(체육관·사무실·라커룸·경기장·밤) + 인물 스프라이트 크게(말하는 사람만 밝게)
- `data.c`: `build_story_team` (리부트 배구단), `build_story_opp` (한빛대학교)
- 저장: 자작 롬의 정식 방법대로 SD 카드(DLDI)의 `/spike_manager.sav` 파일에 쓴다. 카드가 없으면 카트리지 저장 칩을 써 본다 (`main.c` plat_save)
  - 플래시카트·melonDS: 드라이버를 알아서 넣어 준다. melonDS 는 설정의 DLDI 탭에서 SD 카드를 켠다
  - DeSmuME: 기본으로는 SD 카드가 없다. `make M3D=1 dldipatch` 로 R4 드라이버를 넣은 롬을 쓰고 Config → Slot 1 을 R4 로 바꿔 폴더를 고른다 (명령줄 `--slot1=R4 --slot1-fat-dir=폴더`)
  - 출처: https://blocksds.skylyrac.net/docs/guides/filesystem/ (2026-12-23)

## 중계 상태·검증 문서

- 일반 걷기·공 들고 걷기는 각각 사용자 선택 원화를 적용했다. 수비 이동과 접촉 자세의 전환, 서브 우선 통행, 다이빙 좌우 및 미구현 방향은 [자세 목록](../docs/POSE_CATALOG.md)의 현행 적용 상태를 따른다.
- 공 가독성·구면 회전, 경기·서브 카메라 여백, 리플레이와 최근 실기 전송 검증은 [게임 설계](../docs/GAME_DESIGN.md)의 중계 화면 현행 사양을 따른다.
- 그림 후보·사용자 선택·관절 측정·원화색 보존 변환 절차는 [아트 파이프라인](../docs/ART_PIPELINE.md)을 따른다.

저장소 루트에서 필요한 항목을 실행한다. 코드 변경 범위에 맞는 검사를 골라 사용한다.

| 명령 | 확인하는 것 |
|---|---|
| `make -C native gait-check` | 실제 경기의 정지 수비 그림 이동·접촉 구간 밖 미끄러짐 |
| `make -C native presentation-check` | 서브 우선 통행·수비 이동 분리·걷기 문턱·다이빙 좌우·공 전경 표시 |
| `make -C native hand-check` | 프레임별 손·공 투영과 자세 선택 |
| `make -C native camera-check` | 경기 여백·서브 준비 안정성·드리블 최저점 |
| `make -C native replay-check` | 실제 재생 진입·점수 보존·A 복귀 |
| `make -C native ball-check` | 구면 회전·경계·회전 각도 기록 |
| `make -C native sprite-check` | 전송 행 간격·영역 축소·이웃 칸 보존 |
| `make -C native contact` | 실제 경기의 공 접촉 거리·프레임·네트 통과 |
| `python3 nds/tools/check_sprite_data.py --source` | 압축·메타·방향 표·칸 경계와 원화 잘림 후보 |
