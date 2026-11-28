# 게임 안에서 붙이는 머리카락 — 생성 배치

`layer_queue.sh`는 사파리 ChatGPT의 기존 `gpt_edit.py`로 **제작 후보만** 받는다. 몸체·얼굴은 공통이고 머리카락을 장비처럼 붙이는 제작 방식이다. 게임 엔진의 머리 부착 기능·프레임 등록·팔레트 변환·롬 빌드는 이 배치에 들어 있지 않다.

기존 화풍·그림 도구·새 그림 선택 규칙은 저장소 `AGENTS.md`가 기준이다. 새 그림을 보여 주고 사용자가 선택하기 전 게임 입력에는 연결하지 않는다. 이 도구에는 적용·자동 승인 명령 자체가 없다.

## 준비된 범위

| 후보 | 기본 수량 | 내용 |
|---|---:|---|
| 공통 기준 | 4 | 머리카락 없는 기준 전신 1장, 수평·위·아래 고개 기준 3장 |
| 공통 몸체·얼굴 | 111 | 현재 `sprite_data.h`의 99자세 + 새 만세 6장 + 전용 하이파이브 6장 |
| 앞에 오는 팔·손 마스크 | 111 | 몸체와 같은 캔버스의 흑백 가림 마스크 |
| 머리카락 | 48 | 4머리 × 3고개 각도 × (앞머리 1 + 뒷머리·묶음의 정지/좌/우 흔들림 3) |
| 합계 | 274 | 순차 요청. 한 번에 전부 생성하는 것이 기본 동작은 아님 |

현재 옆모습과 좌우 반전에 맞춘 기본 계획이다. 정면·뒷모습·사선 머리는 `prepare --views`로 추가할 수 있다. 그 방향의 몸체·엔진 방향 처리가 저절로 생기는 것은 아니다. 단발·똥머리도 흔들림 부품은 두개골 크기를 유지하며 끝부분만 움직이도록 요청한다.

## 실행

저장소 루트에서 실행한다. 사파리 ChatGPT 로그인과 Apple Events JavaScript 허용은 기존 [안내](README.md)를 따른다. 배치 실행 중에는 사파리의 해당 탭이나 옛 생성 큐를 동시에 조작하지 않는다. 새 배치끼리는 전역 잠금으로 동시 실행을 막는다.

```bash
# 최초 계획·요청문·부착점 양식 준비. 그림 생성은 하지 않는다.
zsh nds/tools/gpt/layer_queue.sh prepare

# 계획이 이미 있으면 이 명령부터. 원본 계획은 덮어쓰지 않는다.
zsh nds/tools/gpt/layer_queue.sh status

# 기준 몸체 한 장부터 생성. 기본 생성 수는 1장이다.
zsh nds/tools/gpt/layer_queue.sh run --scope reference --limit 1

# 받은 결과의 확대 시트와 검토 보고서
zsh nds/tools/gpt/layer_queue.sh review

# 같은 명령을 다시 실행하면 저장된 후보를 건너뛰고 이어 간다.
zsh nds/tools/gpt/layer_queue.sh run --scope reference --limit 3

# 문제였던 만세·하이파이브를 우선 생성: 몸체와 가림 마스크, 필요한 기준 포함
zsh nds/tools/gpt/layer_queue.sh run --scope celebration --limit 6

# 머리 부품만. 필요한 머리 기준도 자동으로 먼저 만든다.
zsh nds/tools/gpt/layer_queue.sh run --scope hair --limit 8

# 특정 자세만. 직전 동작 등 필요한 참조도 포함한다.
zsh nds/tools/gpt/layer_queue.sh run --only body/HIFIVE3 --limit 3

# 명시적으로 선택 범위 전부 실행. 한도가 오면 즉시 중단한다.
zsh nds/tools/gpt/layer_queue.sh run --scope all --limit 0
```

한도에 걸리면 종료값 9와 기록을 남기고 멈춘다. 다른 모델로 전환하거나 무한 재시도하지 않는다. 한도가 풀린 뒤 사용자가 같은 명령을 다시 실행하면 이어 간다. 실패도 자동으로 건너뛰어 잘못된 참조를 파생시키지 않는다.

다른 출력 폴더와 고개 방향을 쓸 때는 `--out`을 **명령 앞에** 둔다.

```bash
zsh nds/tools/gpt/layer_queue.sh --out nds/art/incoming/layers_extra prepare \
  --views side_level side_up side_down front_level back_level quarter_front quarter_back
```

## 결과와 재시도

기본 폴더는 `nds/art/incoming/attachment_layers_20261128/`다.

- `plan.json`, `prompts/`: 작업 의존 관계·첨부 순서·한국어 요청문. 기존 몸체는 동작 참조로만 쓰며 새 공통 기준의 얼굴·체형을 우선한다.
- `candidates/reference/`, `body/`, `hair/`, `occlusion/`: 생성 원본. 별도 확대·축소나 배경 제거를 하지 않는다.
- `state.json`, `attempts/`: 입력·출력·도구 해시, 실패·한도·실행 기록. 실제 운송 도구는 가능한 경우 사파리 대화 주소도 보관한다.
- `review/`: 16장씩 검토 시트와 캔버스·알파·가림 마스크 검사 보고서. 시트는 보기 위한 축소본이며 선수 크기 합격 판정이 아니다.
- `attachment_hooks.json`: 몸체의 머리 부착점·각도·배율·발 기준·손 접촉점, 머리 부품의 피벗을 **실제 새 그림에서 측정해 채울 빈 양식**. GPT가 좌표를 지켰다고 가정해 숫자를 채우지 않는다.
- `motion_sequences.json`: 새 만세·하이파이브와 기존 동작의 검토 순서. 엔진 등록·타이밍 반영은 별도다.

원화나 요청문을 바꾼 뒤 기존 결과가 그대로 있으면 오래된 후보라고 표시하고 중단한다. 이력 없이 같은 파일명이 있어도 덮어쓰지 않는다. 마음에 들지 않는 후보와 파생 결과는 보관 후 다시 만든다.

```bash
# 기준 얼굴을 다시 만들 때 파생 결과도 같이 보관해야 한다.
zsh nds/tools/gpt/layer_queue.sh retry reference/body --dependents
zsh nds/tools/gpt/layer_queue.sh run --scope reference --limit 1
```

기존 후보·기록은 `archive/`로 옮긴다. `--dependents`를 빼면 지정한 한 장만 보관한다. 파생 후보가 남아 있다면 다음 실행에서 참조 해시 변경을 감지해 중단한다. 자동으로 수백 장을 다시 생성하지 않는다.

## 실제 부착에 필요한 확인

렌더링 목표 순서는 **뒷머리 → 공통 몸체·얼굴 → 앞머리 → 앞에 오는 팔·손**이다. 앞의 팔·손은 GPT가 다시 그린 팔을 쓰는 것이 아니라, 검토한 마스크로 **원래 몸체 픽셀**을 덮어쓸 계획이다. 긴 머리가 얼굴·팔·네트를 뚫지 않는지 자세별로 확인해야 한다.

머리 부품 좌표에서 부착 피벗을 뺀 뒤 회전·배율을 적용하고 몸체의 머리 피벗으로 옮기는 구조다. 몸체마다 크기를 제각각 바꿔 맞추지 않고 공통 뼈 길이·머리 길이를 기준으로 먼저 검증한다. 왼쪽은 몸체와 머리 피벗·각도를 함께 반전해야 한다.

현재 NDS의 선수 12칸은 완성 전신 프레임용이다. 실제 부착 렌더링을 연결할 때는 머리 부품·가림 부분의 텍스처 칸, 팔레트, 전송량과 그리기 순서도 따로 검증해야 한다. 이 배치는 해당 엔진 변경이 끝났다고 가정하지 않는다.

ChatGPT가 요청한 픽셀 크기·정확한 부착 좌표·투명도를 지킨다는 보장은 없다. 캔버스가 달라도 원본은 보존하고 보고서에 표시한다. 앞머리에 얼굴이 남았는지, 몸체에 머리카락이 남았는지, 마스크가 팔과 정확히 맞는지, 같은 얼굴·뼈 길이인지 **사용자 선택과 수동 검사**가 필요하다. 스크립트 준비·로컬 검증과 실제 이미지 생성 성공을 구분한다.

## 배치 검사

```bash
python3 -m unittest discover -s nds/tools/gpt -p 'test_layer_batch.py'
```

실제 사파리·ChatGPT를 호출하지 않는 운송 대역으로 의존 작업 재개, 한도 중단, 참조 변경, 손상 파일, 기존 파일 보존, 보관·재시도, 검토 자료, 동시 실행 잠금을 검사한다.
