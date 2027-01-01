# 스파이크 매니저 (Spike Manager)

버려진 열두 명이 모인 여자배구단의 감독이 되어 한 시즌을 치르는 시뮬레이션 게임. 경기는 TV 중계처럼 흘러가고, 감독은 작전과 지시로 흐름을 바꾼다.
**닌텐도 DS(홈브루)·맥·윈도우·안드로이드**에서 같은 게임이 돌아간다. 모든 선수·팀·인물 이름은 창작이다. 닌텐도와 관계없는 비공식 팬 제작 게임이다.

아직 개발 중인 시험판이다. 앞으로의 순서는 [로드맵](docs/ROADMAP.md)에 있다.

![경기 화면 (PC 판)](docs/screen_match.jpg)

## 받기

**[릴리스 목록](https://github.com/ep-code-box/volleyball-manager/releases)** 맨 위의 것이 최신이다. 확인한 범위와 알려진 문제는 릴리스마다 적어 둔다.

| 파일 | 대상 |
|---|---|
| `SpikeManager_v…_win.zip` | 64비트 윈도우 10 이상. 압축을 모두 푼 뒤 `SpikeManager.exe` |
| `SpikeManager_v…_mac.zip` | 맥 (애플 실리콘·인텔, macOS 11 이상) |
| `SpikeManager_v…_nds.zip` | DS 에뮬레이터·실기 |
| `SpikeManager.apk` | 안드로이드 7.0 이상, 64비트 ARM (시험용 서명) |

맥은 터미널 한 줄로도 설치된다:

```bash
curl -fsSL https://raw.githubusercontent.com/ep-code-box/volleyball-manager/main/install-mac.sh | bash
```

## 할 수 있는 것

- **이야기**: 1~8화. 대사와 선택지, 팀 훈련·개별 지도·면담·상대 분석으로 한 주를 보내고 경기에 나간다
- **일반 대전**: 여덟 팀 가운데 골라 한 경기. 팀마다 수비와 서브 받는 대형이 다르다
- **온라인 1 대 1**: 방 코드로 만난다. 맥·윈도우·안드로이드는 같은 와이파이에 있으면 목록에 바로 나온다
- **감독 개입**: 작전타임과 결정적 순간에 지시 카드, 언제든 작전판
- **버릇 간파**: 선수마다 버릇이 있고, 읽히면 역이용당한다

## 조작 (PC)

| 키 | 동작 |
|---|---|
| 방향키 · Z · X | 이동 · 결정(A) · 취소(B) |
| S · A · Q · W | X · Y · L · R 단추 |
| Enter · Shift | START(세트 넘기기) · SELECT(배속) |
| 아래 화면 클릭 | 터치 |
| V | 가로·세로 바꾸기 |
| Tab | 가로 경기에서 감독 화면 열기 |
| M · N | 전체 소리 끄기 · 해설만 끄기 |

휴대폰은 화면을 눌러 조작하고, DS 판 조작은 [NDS 안내](nds/README.md)에 있다.

## 경기 읽기

선수마다 **서브 시그니처**(스파이크 서브 / 점프 플로터 / 스탠딩 플로터, 무회전 변화량, 서브 위치, 선호 구역 1·5·6·짧은 서브·리시버 사이, 루틴 횟수)와
**행동 습관**(`HABITS`, 조건 → 행동)이 있다. 습관이 나올 때마다 상대 감독에게 근거가 쌓이고, 분석력에 따라 간파되면
수비 위치·블로킹·서브 목표로 역이용당한다. 공격은 크로스/직선 방향까지 정해져 낙하 지점과 수비수가 달라진다.

상대가 연속으로 득점하면 **작전타임**, 세트포인트 같은 결정적 순간에는 **벤치 사인** 차례가 와서 중계가 멈추고 지시 카드 세 장이 나온다.
카드는 그 순간의 실제 기록으로 만들어진다: 잘 되는 공격수, 상대의 약한 리시버, 간파한 버릇, 상대 최다 득점자. 지시는 몇 랠리 동안 이어진다.

| 분류 | 카드 | 효과 / 대가 |
|---|---|---|
| 공격 | ○○에게 맡겨라 / 빠른 배구로 흔들어라 | 토스 집중·공격력 ↑ / 체력 소모 ↑ · 속공 ↑ 블로커 분산 / 리시브 나쁘면 무리 |
| 수비 | ○○ '습관' 대비 / ○○ 집중 마크 / 끝까지 걷어 올려라 | 습관이 나오면 코스를 읽음(세트 끝까지) · 블로킹 ↑ · 디그 ↑ |
| 서브 | 목적타: ○○ / 강서브 / 넣고 보자 | 리시브 흔들기 · 에이스↑ 범실↑ · 범실 크게 ↓ 에이스 ↓ |
| 멘탈 | 괜찮아, 하나씩 가자 | 자신감 즉시 회복 (작전타임 전용) |

# 개발 안내

게임 코드는 `nds/source/`(C) 하나이고 DS 롬과 PC·휴대폰(Godot 4.5) 판이 같은 코드를 쓴다. PC 판은 Godot 이 GDExtension(`native/`)으로 그 코드를 돌리고 화면·입력·선수 3D 를 맡는다.

## 빌드와 실행

저장소 폴더에서:

```bash
make -C nds                 # DS 롬 nds/spike_manager.nds (BlocksDS)
make -C native              # PC 본체 bin/libspike.dylib
/Applications/Godot.app/Contents/MacOS/Godot --path .
```

- 실행 인자(`--` 뒤): `--scale=3` 위 화면 3D 배수(1~4), `--seed=123`, `--land` 가로
- 검사: `make -C native check` (모든 검사를 한 번에. 경기 쪽을 고치면 골라 돌리지 않는다)
- 밸런스: `make -C native sim` (300경기)

## 안드로이드 APK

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

## 구조

| 위치 | 역할 |
|---|---|
| `nds/source/engine.c`·`data.c` | 랠리 시뮬레이터, 선수·감독·팀 데이터 |
| `nds/source/story.c` (+ `nds/story/*.txt` 대본) | 스토리 모드: 대사, 허브, 면담, 훈련 |
| `nds/source/view.c` | 위 화면 TV 중계 (카메라, 이동·접촉 동작, 공 회전, 실제 리플레이, 컷신) |
| `nds/source/ui.c`·`gfx.c` | 아래 화면 감독 태블릿, 그리기 함수 |
| `nds/source/game.c` | 한 프레임 흐름 (두 판 공용) |
| `nds/source/live3d.c` | DS 의 실시간 3D 선수 (PC 는 `scripts/players3d.gd`) |
| `nds/source/net.c`·`relay/` | 온라인 대전과 중계 서버 |
| `nds/source/main.c`·`r3d.c` | NDS 하드웨어 (화면·3D·입력) |
| `native/` | PC 하드웨어 대역: `shim/nds.h`, 소프트웨어 3D `r3d_host.c`, `host.c`, Godot 연결 `gdext.c` |
| `scenes/spike.tscn`·`scripts/spike_main.gd` | Godot: 화면 두 장 표시 + 키보드·마우스 입력 |
| `nds/tools/` | 그림·글꼴·대본 → C 데이터 변환기 |

엔진은 랠리를 '비트' 목록(공이 한 번 날아가는 구간)으로 만들고, 화면은 그걸 재생만 한다.

## 문서

| 문서 | 내용 |
|---|---|
| [로드맵](docs/ROADMAP.md) | 버전별 주제와 순서 |
| [게임 설계](docs/GAME_DESIGN.md) | 방향, 루프, 스토리 모드 |
| [엔진 규격](docs/ENGINE_SPEC.md) | 경기 규칙과 그것을 지키는 검사 |
| [멀티 대전](docs/MULTIPLAYER.md) | 온라인 설계와 중계 서버 |
| [NDS 안내](nds/README.md) | DS 판 조작·구조·검사 |
| [에이전트 안내](AGENTS.md) | 작업 규칙과 전체 문서 목록 |

## 라이선스

소스 코드는 MIT 다. 그림·모델·소리·이야기·제목은 MIT 가 아니며 허락 없이 따로 쓰거나 다시 배포할 수 없다. 자세한 것은 [LICENSE](LICENSE).
