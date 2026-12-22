#!/bin/zsh
# 헤어 세트: 동작 16개 모음 시트(art/hair/sheets/g<번호>.png) + 머리 견본(hair<스타일>.png)을 ChatGPT 에 한 번에 첨부 → 16명 머리만 바꾼 시트
#   결과 ~/Downloads/gpt_images/hairsheets/g<시트>_h<스타일>.png → tools/hairsplit.py 가 칸별로 잘라 art/gpt_h<스타일>/
#   스타일 번호 = 엔진 hair_style: 0 단발 1 짧은 포니테일 2 똥머리 3 긴 포니테일
cd $(dirname $0)
D=../../art/hair/sheets; O=~/Downloads/gpt_images/hairsheets
typeset -A H
H[0]="귀 아래 길이의 단정한 단발(앞머리 있음, 묶지 않음)"
H[1]="뒤통수 높이로 묶은 짧은 포니테일(앞머리 있음)"
H[2]="정수리 뒤에 둥글게 틀어 올린 똥머리(앞머리 있음, 늘어지는 머리 없음)"
H[3]="뒤통수 높이로 묶어 등 가운데까지 내려오는 긴 포니테일(앞머리 있음)"
for round in 1 2 3; do
for s in 1 0 2 3; do for g in 0 1 2 3 4; do
  o=$O/g${g}_h$s.png; [ -f $o ] && continue
  n=$(python3 -c "import json;print(len(json.load(open('$D/groups.json'))[$g]))")
  echo "== g$g h$s"
  NEWCHAT=1 python3 -u gpt_edit.py $D/g$g.png,$D/hair$s.png "첫 번째 그림은 같은 선수의 동작 ${n}개를 칸에 놓은 것입니다. 두 번째 그림은 머리 모양 견본입니다. 첫 번째 그림을 칸 배치·자세·몸·팔다리·손·옷·선화·크기·여백까지 완전히 똑같이 두고, ${n}명 모두의 머리 모양만 두 번째 그림처럼(${H[$s]}) 바꿔 주세요. 각 동작에 맞게 머리카락이 자연스럽게 움직이게, 머리에 가려졌던 어깨·등·팔은 자연스럽게 그려 넣기. 머리색은 거의 검정, 순백 배경, 칸을 옮기거나 사람을 더하거나 빼지 않음." $o > /tmp/ge.$$ 2>&1; grep -E "받음|ERR|시간 초과|no |wait" /tmp/ge.$$; grep -q "한도" /tmp/ge.$$ && { echo "한도 — 큐 멈춤"; exit 9; }
done; done
# 다 돌았으면 검사: 다른 시트 동작을 그렸거나 칸이 어긋난 결과는 _다시/ 로 옮기고 한 번 더 (최대 3바퀴)
python3 ../hairsheet_check.py --move | tee /dev/stderr | grep -q "옮김" || break
done
echo 큐끝
