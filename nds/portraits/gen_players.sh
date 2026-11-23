#!/bin/bash
# 경기 선수 얼굴 (표정 1장씩): bash gen_players.sh [키 ...]  — 이미 있으면 건너뜀
cd "$(dirname "$0")"; mkdir -p raw
STYLE="anime illustration, visual novel character portrait, clean lineart, soft cel shading, vivid colors, attractive pretty face, upper body, wearing a plain volleyball jersey with no logos, plain pastel background, looking at viewer"
COMMON="--base-model flux2-klein-4b -q 4 --steps 4 --width 512 --height 640 --mlx-cache-limit-gb 8"
while IFS='|' read -r key seed desc; do
  [[ -z "$key" || "$key" == \#* ]] && continue
  if [ $# -gt 0 ] && [[ " $* " != *" $key "* ]]; then continue; fi
  [ -f "raw/$key.png" ] || mflux-generate-flux2 $COMMON --seed "$seed" --prompt "$STYLE, $desc" --output "raw/$key.png"
  echo "완료: $key"
done < players.tsv
