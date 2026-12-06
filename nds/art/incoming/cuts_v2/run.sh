#!/bin/bash
# 컷신 9장 기본 화풍으로 다시 그리기: 첨부1 화풍 설정화, 첨부2 승인 일러스트, 첨부3 예전 컷(구도만)
cd "$(dirname "$0")/../../.."
COMMON="첨부 1·2는 이 게임의 기본 화풍입니다(깔끔한 평면 애니 선화, 성숙한 얼굴, 8등신 늘씬한 비율, 보라빛 검은 긴 포니테일). 첨부 3은 예전 컷으로 구도와 장면 내용만 참고하고 화풍·얼굴·몸 비율은 절대 따라 하지 마세요. 첨부 1·2와 완전히 같은 화풍으로 첨부 3의 장면을 새로 그려 주세요. 가로 16:9 한 장. 우리 팀은 빨강·검정 민소매 유니폼, 몸에 붙는 아주 짧은 검정 스판 하의, 검정 무릎 보호대, 흰 팔꿈치 보호대. 상대 팀은 초록 유니폼. 공은 노랑·파랑. 성인 여자 선수. 글자·등번호·로고·말풍선 없음. 장면: "
req() { # 이름 예전그림 장면
  out=art/incoming/cuts_v2/$1.png
  [ -f "$out" ] && { echo "있음 $1"; return; }
  echo "요청 $1 $(date +%T)"
  # 다른 세션이 같은 Safari 탭으로 요청 중이면 기다린다 (서로 남의 그림을 받아 감)
  while pgrep -f "gpt_edit.py|gpt_ask.py" >/dev/null; do echo "다른 요청 대기 $(date +%T)"; sleep 30; done
  log=$(NEWCHAT=1 python3 -u tools/gpt/gpt_edit.py art/ref/style_ok_sheet.png,art/ref/title_kv_1536.png,$2 "$COMMON$3" "$out" 2>&1); echo "$log"
  # 가로 16:9 가 아니면 남의 그림(스프라이트·시트)이라 버린다
  if [ -f "$out" ] && ! python3 -c "from PIL import Image;import sys;w,h=Image.open('$out').size;sys.exit(0 if w>1.5*h else 1)"; then mkdir -p art/incoming/cuts_v2/bad; [ -f "$out" ] && mv "$out" "art/incoming/cuts_v2/bad/$1_$(date +%H%M%S).png"; fi
  [ -s "$out" ] && echo "받음 $1" || echo "실패 $1"
}
for n in "$@"; do case $n in
spike_p1) req $n art/cuts/spike2/p1.png "네트 위로 높이 뛰어오른 공격수가 팔을 크게 뒤로 젖히고 위의 공을 노려본다. 아래에서 올려다보는 각도, 체육관 조명 역광, 속도선." ;;
spike_p2) req $n art/cuts/spike2/p2.png "공을 때리는 순간의 클로즈업. 손바닥이 공에 닿고 충격 섬광, 이를 악문 진지한 표정, 포니테일이 휘날림." ;;
spike_p3) req $n art/cuts/spike2/p3.png "공이 상대 코트 바닥에 꽂히는 순간. 바닥 가까운 낮은 각도, 공 주위에 충격 먼지와 파편, 뒤에서 초록 유니폼 상대 선수들이 놀라 바라본다." ;;
block_p1) req $n art/cuts/block/p1.png "상대(초록) 공격수가 네트 너머에서 뛰어오르고, 우리 팀(빨강) 블로커가 뛰기 직전 노려본다. 앞쪽에 블로커 옆얼굴 클로즈업." ;;
block_p2) req $n art/cuts/block/p2.png "빨강 유니폼 블로커 세 명이 네트 위로 두 손을 뻗어 공을 막는 순간, 손에 막힌 공에 충격 섬광. 네트 정면 각도. 네트를 몸으로 건드리지 않고 곧게 위로 뜀." ;;
block_p3) req $n art/cuts/block/p3.png "블로킹 득점 뒤 빨강 유니폼 두 선수가 하이파이브하며 환호, 뒤로 공이 상대 코트에 떨어져 있고 관중석이 들끓는다." ;;
dig_p1) req $n art/cuts/dig/p1.png "낮게 자세를 잡은 리베로(같은 디자인의 노랑·검정 유니폼)가 날아오는 공을 노려본다. 두 팔을 모아 리시브 준비, 정면 낮은 각도." ;;
dig_p2) req $n art/cuts/dig/p2.png "리베로(노랑·검정 유니폼)가 몸을 날려 한 팔로 공을 건져 올리는 순간, 무릎이 바닥에 스치고 공 주위에 회전선." ;;
dig_p3) req $n art/cuts/dig/p3.png "바닥에 엎드린 리베로(노랑·검정 유니폼)가 떠오른 공을 올려다보며 웃고, 뒤에서 빨강 유니폼 동료들이 달려온다." ;;
esac; done
