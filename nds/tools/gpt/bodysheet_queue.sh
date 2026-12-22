#!/bin/zsh
# 체형 보정: 헤어 시트 결과(hairsheets/g*_h*.png)를 다시 ChatGPT 에 첨부해 체형만 글래머러스하게 (사용자 "얇아졌다, 더 글래머러스·매력적으로")
#   자세·머리·유니폼 노출 정도는 그대로 → ~/Downloads/gpt_images/bodysheets/ → SHEETS=그 폴더 hairsplit.py
cd $(dirname $0)
I=~/Downloads/gpt_images/hairsheets; O=~/Downloads/gpt_images/bodysheets; mkdir -p $O
D=../../art/hair/sheets
for round in 1 2 3; do
for f in $I/g*_h*.png; do b=$(basename $f); [ -f $O/$b ] && continue
  g=${b#g}; g=${g%%_*}
  n=$(python3 -c "import json;print(len(json.load(open('$D/groups.json'))[$g]))")
  echo "== $b"
  NEWCHAT=1 python3 -u gpt_edit.py $f "첨부한 그림은 같은 선수의 동작 ${n}개를 칸에 놓은 것입니다. 칸 배치·자세·팔다리 위치·머리 모양·얼굴·유니폼 모양과 노출 정도·선화를 그대로 두고, ${n}명 모두의 체형만 더 글래머러스하고 매력적인 건강한 여자 배구 선수 체형으로 바꿔 주세요: 지금보다 마르지 않게, 볼륨 있는 가슴과 골반, 잘록한 허리, 탄탄하고 굵은 허벅지와 엉덩이, 근육이 살짝 보이는 팔. 다리 길이·키는 그대로. 순백 배경, 칸을 옮기거나 사람을 더하거나 빼지 않음." $O/$b > /tmp/ge.$$ 2>&1; grep -E "받음|ERR|시간 초과|no |wait" /tmp/ge.$$; grep -q "한도" /tmp/ge.$$ && { echo "한도 — 큐 멈춤"; exit 9; }
done
SHEETS=$O python3 ../hairsheet_check.py --move | tee /dev/stderr | grep -q "옮김" || break
done
echo 큐끝
