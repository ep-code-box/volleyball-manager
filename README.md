# Spike Manager (가제)

여자배구 팀 경영 게임. 경기는 TV 중계 화면으로 시뮬레이션되고, 멋진 장면은 유사 라이브2D 컷신으로 연출된다.
선수 카드 뽑기로 로스터를 꾸린다.

- **게임 코드는 하나**: `nds/source/` (C). NDS 롬과 PC(Godot) 판이 같은 코드를 쓴다
- PC 판: Godot 4.5 가 GDExtension(`bin/libspike.dylib`, 소스 `native/`)으로 그 C 코드를 그대로 돌리고, 화면 두 장과 입력만 맡는다
- 화면: NDS 레이아웃 — 위 256×192 TV 중계, 아래 256×192 정보·조작 (PC 창 512×768, 위 화면 3D는 3배 해상도로 그려 매끈하게)

## 실행 (PC 판)

```bash
make -C native          # nds/source 를 바꿨으면 다시 (bin/libspike.dylib)
/Applications/Godot.app/Contents/MacOS/Godot --path /Users/lastep/Code/volleyball-manager
```

조작: 방향키 · Z=A · X=B · S=X · A=Y · Q=L · W=R · Enter=START · Shift=SELECT · 아래 화면 클릭=터치
인자 (`--` 뒤): `--scale=3` 위 화면 3D 배수(1~4), `--seed=123`
창 없이 화면 찍기: `Godot --headless --path . -s tools/core_shot.gd -- --out=/tmp/x --frames=700 --keys=DOWN@10,A@20`

## 예전 GDScript 프로토타입

`scenes/main.tscn` + `scripts/` 의 GDScript 엔진은 NDS 포팅 전 첫 프로토타입이다. 지금 게임은 `nds/source/` 가 기준이고 이 코드는 더 고치지 않는다 (밸런스 실험 도구만 남김).

밸런스 점검 (200경기 시뮬) / 감독 교체 실험:

```bash
/Applications/Godot.app/Contents/MacOS/Godot --headless --path /Users/lastep/Code/volleyball-manager -s tools/sim_test.gd
/Applications/Godot.app/Contents/MacOS/Godot --headless --path /Users/lastep/Code/volleyball-manager -s tools/coach_swap.gd
```

## 구조

| 파일 | 역할 |
|---|---|
| `scripts/model/player.gd` | 선수(VBPlayer): 기술·신체·멘탈 능력치, 특성, 공격 성향, 체력·자신감. `rating()`이 상황 보정을 한 번에 처리 |
| `scripts/model/coach.gd` | 감독·코치(VBCoach): 서브 전략, 템포, 에이스 의존, 블로킹 전술, 작전타임·교체 기준, 상대 분석 |
| `scripts/model/team.gd` | 팀(VBTeam): 12인 로스터, 주전·리베로, 코치진 보너스, 작전타임·교체 횟수 |
| `scripts/sim/match_engine.gd` | 랠리 시뮬레이터. 서브→리시브→토스→공격→블로킹→디그 확률 판정, 5-1 로테이션, 리베로 교체, 25점/15점 세트. 화면과 분리된 순수 로직이라 NDS(C) 포팅 기준 |
| `scripts/data/team_db.gd` | 팀·선수 데이터 (실존 선수 모티브의 가상 선수) |
| `scripts/view/broadcast_view.gd` | 사이드 하이 앵글 중계 카메라, 공 추적 팬, 스코어 버그·자막·세트 종료 패널 |
| `scripts/view/cutscene.gd` | 하이라이트 컷인. 레이어(뒷팔/포니테일/몸/머리/앞머리/앞팔)별 피벗 회전 + 호흡·흔들림 |
| `scripts/ui/bottom_panel.gd` | 세트 스코어표, 문자중계, 컷신 중 선수 카드, 배속·세트 스킵·컷신 토글 |

선수마다 **서브 시그니처**(스파이크 서브 / 점프 플로터 / 스탠딩 플로터, 무회전 변화량, 서브 위치, 선호 구역 1·5·6·짧은 서브·리시버 사이, 루틴 횟수)와
**행동 습관**(`VBPlayer.HABITS`, 조건 → 행동)이 있다. 습관이 나올 때마다 상대 감독에게 근거가 쌓이고, 분석력에 따라 간파되면
수비 위치·블로킹·서브 목표로 역이용당한다. 공격은 크로스/직선 방향까지 정해져 낙하 지점과 수비수가 달라진다.

### 경기 중 개입 (감독 지시 카드)

플레이어는 핑크스톰 감독이다. 상대가 3연속 득점하면 **작전타임**, 세트포인트가 되면 **벤치 사인** 순간이 와서
중계가 멈추고 아래 화면(벤치 태블릿)에 지시 카드 3장이 뜬다 (클릭 또는 1~3 키).
카드는 그 순간의 실제 데이터로 만들어진다: 지금 가장 잘 되는 공격수, 상대의 약한 리시버, 간파했거나 징후가 보인 상대 습관,
이번 세트 상대 최다 득점자. 지시는 몇 랠리 동안 이어지고, 통하면 "지시 적중!" 자막과 함께 컷신 확률이 오른다.

| 분류 | 카드 | 효과 / 대가 |
|---|---|---|
| 공격 | ○○에게 맡겨라 / 빠른 배구로 흔들어라 | 토스 집중·공격력 ↑ / 체력 소모 ↑ · 속공 ↑ 블로커 분산 / 리시브 나쁘면 무리 |
| 수비 | ○○ '습관' 대비 / ○○ 집중 마크 / 끝까지 걷어 올려라 | 습관이 나오면 코스를 읽음(세트 끝까지) · 블로킹 ↑ · 디그 ↑ |
| 서브 | 목적타: ○○ / 강서브 / 넣고 보자 | 리시브 흔들기 · 에이스↑ 범실↑ · 범실 크게 ↓ 에이스 ↓ |
| 멘탈 | 괜찮아, 하나씩 가자 | 자신감 즉시 회복 (작전타임 전용) |

효과 측정: `tools/card_value.gd` (같은 시드·같은 순간에서 쓴 경우 vs 안 쓴 경우), `tools/order_test.gd` (정책별 승률)

엔진은 랠리를 '비트' 목록(공이 한 번 날아가는 구간)으로 만들고, 화면은 그걸 재생만 한다.
하이라이트 후보는 엔진이 중요도를 매기고, 화면이 세트·매치 포인트 가중치와 쿨다운으로 재생 여부를 정한다.

## 컷신 아트 교체

지금 캐릭터는 도형으로 그린 임시 레이어다. ComfyUI로 레이어별 PNG를 뽑아
`cutscene.layer_tex["head"] = load(...)` 처럼 넣으면 같은 피벗·애니메이션으로 그려진다.
레이어 이름: `arm_back`, `ponytail`, `body`, `head`, `bangs`, `arm_front`

## 다음 단계

- [ ] 카드 뽑기 (등급, 확률표, 천장, 중복 → 돌파)
- [ ] 로스터·라인업 편집, 선수 교체·작전타임
- [ ] 시즌 일정, 훈련, 재정
- [ ] 컷신 아트 (ComfyUI 레이어 일러스트)
- [ ] 중계 연출: 리플레이 컷, 클로즈업 카메라
