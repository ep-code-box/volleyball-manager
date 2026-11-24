# Gemini 클립 배치 (주기 실행 런북)

목적: Gemini 가 "트래픽 높음" 으로 막히는 시간이 있어서, **주기적으로 한두 개씩** 받아 `art/anim/` 에 쌓는다.
대기열: `art/gemini_queue.json` (priority 낮은 숫자 먼저, status=pending 만)

## 한 번의 실행 순서
1. `art/gemini_queue.json` 을 읽어 `status=pending` 중 priority·순서가 가장 앞인 항목 선택 (이 실행에서 **딱 1개**)
2. 크롬(claude-in-chrome)으로 gemini.google.com 열기 → 새 대화 → **동영상 만들기** + 형식 **GIF** → `art/upload/player_ref.png` 를 첨부(숨은 file input 에 `file_upload`) → 항목의 `prompt` 입력 → 생성
3. "트래픽이 높아 최대 용량" 류 메시지가 나오면: 그 항목의 `attempts` 만 +1, 다른 항목을 시도하지 말고 **즉시 종료** (다음 주기에 다시)
4. 생성되면 GIF 를 다운로드(크롬 다운로드 설정은 확인창 없음) → `art/incoming/` 로 온 파일을 `art/anim/<out>` 으로 옮기고 status=done
5. 받은 클립은 **게임에 자동 반영하지 않는다**. 사람이 `tools/anim_frames.py` 대응표를 채운 뒤 `python3 tools/mksprite.py` 를 돌린다 (공이 그려졌는지, 인물이 바뀌지 않았는지 눈으로 확인)
6. attempts 가 5 를 넘은 항목은 status=failed 로 두고 보고에 적는다 (프롬프트 수정 필요)

## 규칙
- 사용자의 Gemini 계정을 쓰되, 결제·설정 변경·로그아웃은 하지 않는다
- 한 번에 많이 요청하지 않는다: 하루 네 번(9·13·17·21시대), 한 번에 1개. 막히면 queue.json 의 last_block 에 시각을 적고 2시간 쿨다운 (연달아 요청하면 막힐 가능성이 높아진다는 가설)
- 생성물은 성인 선수 설정, 19금 아래 (`docs/ART_PIPELINE.md` 연출 방향)
- 실존 팀·리그 로고가 나오면 폐기하고 다시 요청

## 영상이 막히면: 이미지 시트 (2026-11-24, 성공)
- Gemini **이미지** 생성은 영상 혼잡과 무관하게 바로 된다. 동작을 `가로 4칸 × 세로 2줄` 연속 동작 시트로 요청한다 (기준 그림 `art/upload/player_ref.png` 첨부, 같은 대화에서 이어 요청하면 인물 유지)
- 받은 시트: `art/sheets/sheet_<이름>.png` (원본은 `art/incoming/`). `mkanim.load_frames` 가 칸을 잘라 위→아래, 왼→오 순서로 프레임을 만든다 → `tools/anim_frames.py` 에 `("이름", 칸번호, mode)` 로 대응
- 받은 것: serve_jump(8), walkside(걷기4+옆걸음4), cheersad(환호4+실망4), floatmisc(플로터4+튕기기2+허들2)
