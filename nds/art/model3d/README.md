# 3D 선수 모델 원본

게임의 선수는 모두 여기 모델 하나에서 나온다. **이 폴더가 원본이고, 다른 곳의 `.glb` 는 사본이거나 시험판이다.**

| 파일 | 무엇 | 만든 곳 |
|---|---|---|
| `player_v02.vroid` | VRoid Studio 편집 원본 (체형·기본 얼굴) | 사용자 |
| `player_v02.glb` | 위를 VRM0 으로 내보낸 것 (키 1.70m, T 자세) | VRoid Studio |
| `jaw_ref.glb` | 턱이 매끈하던 첫 유니폼 모델. `face.py` 가 턱선 기준으로만 읽는다 | 예전 `paint_uniform.py` (다시 만들 수 없어 보관) |
| `player_v16.glb` | **지금 게임에 쓰는 완성 모델** (새 유니폼 상의, 새 초상에 맞춘 눈매·눈썹. 2026-12-22) | `tools/model3d.py build` |
| `jobs.json` | 동작별 렌더 설정(카메라·선 굵기·장면 수)과 머리·앞머리 짝 | 손으로 고친다 |

자세는 `tools/blender/poses/*.json`, 머리 모양 열여덟 가지는 모델이 아니라 `tools/blender/hair.py` 코드다.

## 고치는 차례
```
player_v02.glb ─ paint_uniform.py(옷·머리) ─ face.py(얼굴·귀) ─ wear.py(상의) ─▶ player_v16.glb
                                                                   ├─ toon.py ─ mk3d.py ─▶ DS 그림 (nitrofs_3d, m3d_data.*)
                                                                   └─ hair_export.py·bones_all.sh ─ mk3d_pc.py ─▶ PC 모델 (assets/player3d)
```
`nds/` 에서:
```bash
python3 tools/model3d.py build                 # 완성 모델 다시 만들기
python3 tools/model3d.py check                 # 저장된 모델과 같은지 검사 (커밋 전에)
python3 tools/model3d.py jobs /작업폴더/hs_bob bob   # 렌더 설정 쓰기 → 설정마다 blender … toon.py -- jk_이름.json
python3 tools/mk3d.py hs_bob,hs_short,hs_bun,hs_long,hs_braid   # 다섯 벌을 DS 그림으로
```
PC 모델: 몸과 얼굴은 `model_0.bin` 하나, 머리는 겉면만 `hair_0~17.bin` (모양마다 몸을 통째로 두면 한 벌에 4.4MB).

## 머리 모양이나 장비를 바꿀 때
1. 머리 모양: `tools/blender/hair.py` 의 `STYLES` (순서가 `source/look.h` 의 HAIR_ 번호). 머리마다 `hair_export.py -- player_v16.glb 머리 = /작업폴더/pc_hair/머리.json` (`=` 은 STYLES 에 적힌 앞머리)
2. `python3 tools/mk3d_pc.py /작업폴더 --model-only` → PC 의 `model_0.bin`·`hair_N.bin`
3. `python3 tools/ds_headwrap.py` → `ds_head.npz`. DS 머리선·묶은 다발은 `tools/ds_head.py` 의 `LINE_`·`TAIL`·`STYLE`
4. `HAIRS="새머리" ONLYHAIR=1 zsh tools/cut3d/build.sh` → DS 컷신용 가벼운 머리
5. 묶기: `mkds3d.py` → `/usr/bin/python3 mkkit_pc.py` → `mkcut3d.py` → `mkhero.py`, 그다음 두 판 빌드

묶은 머리가 늘어지는 방향: PC 는 머리 뼈 여섯 마디가 원본대로 휘지만 DS 는 첫 마디 하나만 쓴다. 그대로 옮기면 등을 뚫고 가슴 앞으로 나와서, `ds_tail.py` 가 동작 장면마다 등·뒤통수·바닥을 피해 늘어지는 방향을 정한다 (`mkds3d.py` 가 부른다. 하이라이트 주인공도 같은 방향을 쓴다)
DS 보통 모델은 한 명이 앞에서 쓰는 면이 `live3d_data.h` 의 `L3_FRONT` 다. 고치면 이 숫자가 늘지 않았는지 본다 (한 화면 2048면). 허벅지 맨 위 고리는 골반에 붙인다: 다리에 붙이면 숙일 때 뒤로 솟는다

장비 자리는 두 곳에 있다: DS 는 `ds_body.py` 의 `LEGZ`·`ARMZ`(토막)와 `mkds3d.py` 의 `LEGM`·`ARMM`(토막에 입히는 천), PC 는 `scripts/players3d.gd` 의 `LEG`·`ARM`. 누가 하는지는 `source/look.c`.
DS 는 선수마다 몸 96색 + 머리 48색 색표를 쓰고, 머리 그림은 그 경기에 나오는 모양만 올린다. 머리 32~47번은 헤어밴드 밑의 앞머리다: 밴드가 없으면 머리색, 하면 이마 색이 된다 (남겨 두면 작은 화면에서 눈과 붙어 검은 띠로 보인다).

팀 옷 무늬 식은 두 벌이다 (2027-01-01). `mkds3d.py` 의 `motif`·`shorts` 는 PC·DS 컷신·하이라이트 주인공이, `motif_ds`·`shorts_ds` 는 DS 경기의 작은 모델이 쓴다. 경기 화면의 한 점이 그림 두 줄이라 네 줄보다 가는 무늬는 점박이로 깨지므로, 같은 도안을 굵고 적은 줄로 다시 그린 것이다. 도안을 바꾸면 두 벌을 같이 고친다.
DS 명암표(`live3d.c` `T[4]`)는 살갗에 맞춰 조금 붉다. 천은 `ds_body.py` 의 단계 색에서 그만큼 붉은 기를 빼 두었다. 명암표를 바꾸면 흰 옷(스틸윙즈)의 그늘이 맨살처럼 보이지 않는지 같이 본다.

## 규칙
- 모델을 바꾸면 번호를 올린다 (`player_v17.glb`, `model3d.py` 의 `FINAL`). 예전 완성본은 git 기록에 있으니 폴더에는 지금 것 하나만 둔다
- 모델이나 동작을 바꾸면 DS 와 PC 를 **둘 다** 다시 뽑는다
- 렌더한 PNG(한 번에 900MB)는 저장소에 넣지 않는다. 여기 원본에서 다시 뽑을 수 있다
- Mixamo 원본은 넣지 않는다 (`nds/mixamo.md`)
- 모델 안의 사용 조건 표시가 VRoid 기본값(본인만 사용·재배포 금지·상업 이용 불가)으로 남아 있다. 정식 공개 전에 VRoid Studio 에서 작성자와 조건을 바꿔 다시 내보낸다
