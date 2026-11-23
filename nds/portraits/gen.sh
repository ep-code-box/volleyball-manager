#!/bin/bash
# 인물 초상 생성 (로컬 mflux, 가상 인물). 사용: bash gen.sh 이름 "프롬프트" [seed]
# 결과: portraits/raw/이름.png  → python3 tools/mkportrait.py 가 게임용으로 변환
set -e
cd "$(dirname "$0")"
NAME="$1"; PROMPT="$2"; SEED="${3:-7}"
mflux-generate-z-image-turbo --model avlp12/CyberRealistic-Z-Image-Turbo-v4-mflux-4bit --base-model z-image-turbo \
  --prompt "$PROMPT" --width 512 --height 640 --steps 6 --seed "$SEED" --mlx-cache-limit-gb 8 --output "raw/$NAME.png"
