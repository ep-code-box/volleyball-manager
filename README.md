# Spike Manager (가제)

여자배구 팀 경영 게임. 경기는 TV 중계 화면으로 시뮬레이션되며, 선수는 실시간 3D로 그리고 리플레이와 컷씬에서는 별도 확대 모델을 사용한다.
선수 카드 뽑기로 로스터를 꾸린다.

소스·릴리즈·블로그 미디어의 최종 저장소는 **[ep-code-box/volleyball-manager](https://github.com/ep-code-box/volleyball-manager)** 하나다. 배포 파일은 [릴리즈 목록](https://github.com/ep-code-box/volleyball-manager/releases)에서 받는다. 새 버전과 미디어도 이 저장소에만 올린다.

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

밸런스 점검 (같은 C 엔진으로 300경기): `make -C native sim`

## 안드로이드 APK 빌드

```bash
python3 tools/build_android.py
```

같은 C 본체를 안드로이드 ARM64 공유 라이브러리로 빌드한 뒤,
시험용 서명 APK를 `build/android/SpikeManager.apk`에 만든다.
기존 APK가 있으면 성공한 내보내기 뒤 `SpikeManager.previous.apk`로 직전본 하나만 남긴다.
휴대폰 저장은 Godot의 앱 전용 `user://save.dat`를 사용한다.

맥 기본 경로는 Godot `/Applications/Godot.app`, SDK `~/Library/Android/sdk`,
NDK `28.2.13676358`, JDK `temurin-21.jdk`다.
다른 설치 위치는 `GODOT`·`ANDROID_HOME`·`ANDROID_NDK`·`JAVA_HOME` 환경변수로 지정한다.
Godot 편집기의 안드로이드 SDK·자바 경로도 이 값으로 설정한다.
사용하는 Godot 버전과 같은 내보내기 템플릿의 `android_debug.apk`·`android_release.apk`가 설치돼 있어야 한다.
PC·안드로이드 판은 **세로와 가로**를 고를 수 있다. 타이틀의 "가로 화면/세로 화면" 단추, 경기 중의 돌리기 단추, V 키(PC)로 바꾸고, PC 는 창을 넓히거나 길쭉하게 줄여도 따라간다. 가로 경기는 중계가 화면을 가득 채우고, 화면을 누르거나 Tab 키를 누르면 감독 화면이 오른쪽에서 나온다. 바깥이나 X 를 누르면 들어간다.

휴대폰은 세로 화면에서 아래 화면을 터치해 조작한다. 두 화면은 각각 4:3 비율을 유지해 안전 영역 안에서 최대 크기로 중앙 정렬하며, 긴 화면에서는 위아래 여백이 남는다. 가상 키는 표시하지 않는다.

## 구조

| 위치 | 역할 |
|---|---|
| `nds/source/engine.c`·`data.c` | 랠리 시뮬레이터, 선수·감독·팀 데이터 |
| `nds/source/story.c` (+ `nds/story/*.txt` 대본) | 스토리 모드: 대사, 허브, 면담, 훈련 |
| `nds/source/view.c` | 위 화면 TV 중계 (카메라, 이동·접촉 스프라이트, 공 회전, 실제 리플레이, 컷신) |
| `nds/source/ui.c`·`gfx.c` | 아래 화면 감독 태블릿, 그리기 함수 |
| `nds/source/game.c` | 한 프레임 흐름 (두 판 공용) |
| `nds/source/main.c`·`r3d.c` | NDS 하드웨어 (화면·3D·입력) |
| `native/` | PC 하드웨어 대역: `shim/nds.h`, 소프트웨어 3D `r3d_host.c`, `host.c`, Godot 연결 `gdext.c` |
| `scenes/spike.tscn`·`scripts/spike_main.gd` | Godot: 화면 두 장 표시 + 키보드·마우스 입력 |
| `nds/tools/` | 그림·글꼴·대본 → C 데이터 변환기 |

선수마다 **서브 시그니처**(스파이크 서브 / 점프 플로터 / 스탠딩 플로터, 무회전 변화량, 서브 위치, 선호 구역 1·5·6·짧은 서브·리시버 사이, 루틴 횟수)와
**행동 습관**(`HABITS`, 조건 → 행동)이 있다. 습관이 나올 때마다 상대 감독에게 근거가 쌓이고, 분석력에 따라 간파되면
수비 위치·블로킹·서브 목표로 역이용당한다. 공격은 크로스/직선 방향까지 정해져 낙하 지점과 수비수가 달라진다.

### 경기 중 개입 (감독 지시 카드)

플레이어는 핑크스톰 감독이다. 상대가 3연속 득점하면 **작전타임**, 세트포인트가 되면 **벤치 사인** 순간이 와서
중계가 멈추고 아래 화면(벤치 태블릿)에 지시 카드 3장이 뜬다 (클릭 또는 1~3 키).
카드는 그 순간의 실제 데이터로 만들어진다: 지금 가장 잘 되는 공격수, 상대의 약한 리시버, 간파한 상대 습관,
이번 세트 상대 최다 득점자. 지시는 몇 랠리 동안 이어지고, 통하면 "지시 적중!" 자막과 함께 컷신 확률이 오른다.

| 분류 | 카드 | 효과 / 대가 |
|---|---|---|
| 공격 | ○○에게 맡겨라 / 빠른 배구로 흔들어라 | 토스 집중·공격력 ↑ / 체력 소모 ↑ · 속공 ↑ 블로커 분산 / 리시브 나쁘면 무리 |
| 수비 | ○○ '습관' 대비 / ○○ 집중 마크 / 끝까지 걷어 올려라 | 습관이 나오면 코스를 읽음(세트 끝까지) · 블로킹 ↑ · 디그 ↑ |
| 서브 | 목적타: ○○ / 강서브 / 넣고 보자 | 리시브 흔들기 · 에이스↑ 범실↑ · 범실 크게 ↓ 에이스 ↓ |
| 멘탈 | 괜찮아, 하나씩 가자 | 자신감 즉시 회복 (작전타임 전용) |


엔진은 랠리를 '비트' 목록(공이 한 번 날아가는 구간)으로 만들고, 화면은 그걸 재생만 한다.
하이라이트 후보는 엔진이 중요도를 매기고, 화면이 세트·매치 포인트 가중치와 쿨다운으로 재생 여부를 정한다.

## 다음 단계

- [ ] 카드 뽑기 (등급, 확률표, 천장, 중복 → 돌파)
- [ ] 로스터·라인업 편집 (경기 중 작전타임·교체 장면은 구현)
- [ ] 시즌 일정, 훈련, 재정
- [ ] 컷신 원화 보강 (기준 화풍의 사파리 ChatGPT 원화)
- [x] 중계 연출: 실제 장면 리플레이·클로즈업 카메라

## 현재 구현과 확인 방법

중계 동작·방향 구현 범위는 [자세 목록](docs/POSE_CATALOG.md), 공·카메라·리플레이는 [게임 설계](docs/GAME_DESIGN.md), 선수 저장 규격·검사는 [스프라이트 규격](docs/SPRITE_SPEC.md)이 기준이다. 빌드·입력과 동작별 검증 명령은 [NDS 안내](nds/README.md)에 모았다.
