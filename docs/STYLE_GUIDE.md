# 화풍 연동 가이드 (캐릭터 화풍 → UI·타이틀·배경)

> ## 메인 이미지 (2026-11-25 사용자 확정 — 모든 그림의 기준은 이것 하나)
> **화풍: `~/Code/sd15-test/style_ok_sheet.png` (사본 `nds/art/ref/style_ok_sheet.png`)** — Illustrious-XL v2.0 + 배구 유니폼 LoRA 0.8 + Sprite sheet generator 2 0.4, `sheet_test.py` 시드 11. 굵은 선, 진한 평면 색, 아주 긴 다리.
> 복장만 정리: 검정 스판 하의(남색 반바지 아님), 흰 배경. 이 화풍의 설정화(정면·옆·뒤)를 만들어 `nds/art/ref/main_sheet.png` 로 고정한다 (`~/Code/sd15-test/main_sheet.py`).
> 쓰지 않는 기준: `ref_character.png`(빨강 하의·근육질), `ref_character2.png`(Gemini GIF 기준), `nds/art/ref/model_sheet.png`(엉뚱한 기준으로 받은 Gemini 설정화)
> 스프라이트·초상·UI·키 비주얼은 모두 메인 이미지에 맞춘다. 다른 그림을 기준으로 쓰기 전에 사용자에게 묻는다.

> 캐릭터(선수 스프라이트·초상) 화풍이 정해지거나 바뀌면, 이 문서 순서대로 **UI 틀·로고·타이틀·배경을 같이** 맞춘다.
> 그림 규격은 `SPRITE_SPEC.md`, UI 배치·팔레트는 `UI_DESIGN.md`, 도구는 `ART_PIPELINE.md`.

## 1. 기준 (지금 확정된 것, 2026-11-25)
| 항목 | 기준 | 근거 |
|---|---|---|
| 캐릭터 화풍 | Illustrious-XL v2.0 + 배구 유니폼 LoRA 0.8 + Sprite sheet generator 2 0.4: 깔끔한 평면 애니 선화, 8등신, 긴 다리 | 사용자 "이게 맞긴해" (`~/Code/sd15-test/style_ok_sheet.png`) |
| 유니폼 | 민소매 상의(팀색) · 검정 스판 하의 · 검정 무릎 보호대 · 흰 운동화 | 여자배구 실제 |
| 제목 글꼴 | Black Han Sans (OFL), 금색 그라데이션 + 남색 테두리 + 붉은 입체 그림자 + 흰 스티커 테두리 | `tools/mklogo.py`, 사용자 "픽셀 말고" |
| 본문 글꼴 | Galmuri11 / Condensed (도트, 작은 화면 가독성). 한 묶음(버튼 줄·선택지 목록) 안에서는 한 글꼴 | 사용자 "글자 크기가 다 다르다" |
| UI 틀 | FLUX.2 klein 생성 → 9분할 (`tools/mkui.py`). 둥근 모서리, 남색 몸체 + 산호·금 테 | 시험 시트 `art/ui/kit_*.png` |
| 경기 HUD | 비스듬한 TV 중계 그래픽 (팀색 띠, 금색 밑줄) | `view.c draw_hud` |
| 초상 틀 | 금색 입체 테두리 + 모서리 마름모 (`cv_bevel`) | |

## 2. 색 토큰 (화풍에서 뽑아 모든 화면이 같이 쓴다)
| 토큰 | 값 | 어디에 |
|---|---|---|
| 남색 바탕 | `#161a28` `#1d2234` (C_PANEL·C_CARD) | 패널·카드 안쪽 |
| 밝은 남색 | `#3a4c82` (C_NAVY_L) | 판 윗줄 빛 |
| 금 3단 | `#ffe9a3` `#dba545` `#7c4a16` (C_ORN_L·C_ORN·C_ORN_D) | 테두리·강조·선택 |
| 산호 | `#e84a56` 계열 | 리본·버튼 테 |
| 팀색 | 팀 데이터 (`rgb`) 1.0 / 밝게 1.3 / 어둡게 0.45 | 띠·점수 |
- 캐릭터 화풍을 바꾸면 **유니폼·피부·머리 대표색을 뽑아** 위 표를 다시 정하고, 아래 3절을 모두 다시 돌린다
- 색을 손으로 하나씩 넣지 말고 이 표를 고친 뒤 도구로 다시 만든다 (`gfx.c pal_init`, `mkui.py`, `mklogo.py`)

## 3. 화풍이 바뀌면 같이 다시 만들 것 (순서)
1. **타이틀 키 비주얼** (`art/src/bg_title.png`): 우리 팀 선수들을 **같은 캐릭터 화풍·같은 유니폼**으로 (지금 것은 예전 Gemini 그림이라 유니폼 색·화풍이 다르다). 로고가 위 1/3 을 덮으니 하늘·관중석을 위에 비워 둔다. **ChatGPT(Safari) 에 `style_ok_sheet.png` 를 첨부해서** 뽑고, 사용자가 고른 뒤 → `mkbg.py`
2. **로고 색** (`mklogo.py`): 그라데이션·테두리·리본 색을 2절 토큰에서
3. **UI 틀** (`mkui.py`): FLUX 프롬프트에 2절 색을 16진수로 넣어 다시 뽑고 같은 자리(버튼·패널·칸)를 잘라 넣는다. 모서리 둥글기·테 두께는 캐릭터 선 굵기와 비슷하게
4. **초상** (`mkportrait.py`): 같은 캐릭터 모델·LoRA 로 얼굴 컷 다시 (스프라이트와 얼굴이 다른 사람처럼 보이면 안 된다)
5. **장면 배경** (`mkbg.py`): 캐릭터보다 덜 진하게(채도·대비 낮게) — 사람이 배경 위에서 떠 보이게. 연필 스케치처럼 나오면 프롬프트에 "vibrant colors, painterly, cel shading", 네거티브에 "sketch, lineart, monochrome, desaturated"
6. **컷신·카드 일러스트**: 같은 캐릭터 화풍

## 4. 확인 (바꾼 뒤 반드시)
- 한 화면에 다른 화풍이 섞이지 않았나: 타이틀(키 비주얼·로고·버튼), 대사(초상·배경·대사창), 경기(스프라이트·HUD·아래 표)를 나란히 찍어 본다
- 글자: 같은 묶음 안 글꼴 통일, 테두리에 글자가 닿지 않음 (버튼 높이 15 이상)
- 팔레트: 위 화면 60~63(장식), 184~255(타이틀 로고), 아래 화면 232~254(UI 틀) 이외 칸을 건드리지 않았나
- NDS `make` + PC `make -C native` 둘 다, `tools/core_shot.gd` 로 PC 화면도 찍어 비교

## 5. 그림 만드는 곳 (2026-11-26 확정)
- **모든 그림은 ChatGPT(Safari) 하나**: `nds/tools/gpt/` (`gpt_ask.py` 한 장, `*_queue.sh` 여러 장). 기준 그림 `nds/art/ref/style_ok_sheet.png` 를 같이 첨부
- 한도에 걸리면 풀릴 때까지 기다린다. Gemini·로컬 XL·FLUX 로 대신하지 않는다 (예전 `night2.py`·Gemini GIF·FLUX 안내는 폐기)
