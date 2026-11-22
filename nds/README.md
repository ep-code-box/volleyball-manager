# Spike Manager (가제) — NDS 버전

Godot 프로토타입(`../`)의 매치 엔진·중계·지시 카드·작전판·컷인을 C로 옮긴 NDS 홈브루. BlocksDS로 빌드한다.

```bash
cd /Users/lastep/Code/volleyball-manager/nds
make            # spike_manager.nds
make font       # 소스에 새 한글을 쓰면 폰트 데이터 재생성 후 make
```

엔진 검증 (맥에서 300경기): `cc -O2 -Isource tools/host_test.c source/engine.c source/data.c -lm -o /tmp/vb && /tmp/vb`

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
| `source/engine.c` | 매치 엔진 (match_engine.gd 포팅): 습관·간파·서브 시그니처·지시 카드·작전판 서브 목표 |
| `source/data.c` | 선수 능력치 계산, 두 팀 데이터, 난수 |
| `source/view.c` | 위 화면 중계: 사이드 하이 앵글 투영, 비트 재생, HUD, 컷인 리그 |
| `source/r3d.c` | 3D 하드웨어로 2D 도형 (직교 투영, 그린 순서 = 깊이, 오목 다각형 귀 자르기) |
| `source/gfx.c` | 8bpp 캔버스, Galmuri 한글 출력 |
| `tools/mksprite.py` | 선수 스프라이트 생성: 뼈대 포즈(관절 각도) 62프레임 + 헤어 장식 4종. 기본은 `tools/render3d.py` 입체 렌더(캡슐·구 거리장, 3/4 각도, 4배 렌더 후 축소), `RENDER3D=0` 이면 선 그림 |
| `tools/render3d.py` | Blender 없이 쓰는 입체 렌더러 (numpy). 나중에 Blender 렌더로 교체해도 같은 팔레트 번호 규칙을 따른다 |
| `source/ui.c` | 아래 화면: 스코어표, 문자중계, 선수 카드, 지시 카드, 작전판, 버튼 |

스프라이트는 **스트리밍**: 모든 프레임은 메인 RAM(`SPR_LIB`, 48x56 4bpp 낱장)에 두고, VRAM B에는 선수마다 칸 하나(30칸)만 둔다. 프레임이 바뀐 선수만 수직 귀선 때 칸을 덮어쓴다 → 프레임 수는 VRAM이 아니라 RAM·ROM 용량으로 제한된다.

화면: 위 = BG0 3D(코트·선수·컷인) + BG2 HUD(앞) + BG3 관중(뒤), 아래 = 8bpp 비트맵.
FPU가 없으므로 그리기 경로에서 나눗셈·삼각함수를 피한다 (원은 표, 정점 변환은 곱셈 한 번). 아래 화면은 바뀔 때만 다시 그린다. 현재 60fps.

폰트: Galmuri11 / Galmuri11-Condensed (SIL OFL 1.1).
