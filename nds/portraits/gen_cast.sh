#!/bin/bash
# 인물 얼굴 컷 생성 (로컬 mflux, FLUX.2 klein 4B): 기본 컷 1장 + 표정 5장(편집으로 같은 인물 유지)
# 사용: bash gen_cast.sh [키 ...]   (생략하면 cast.tsv 전부)   이미 있는 파일은 건너뛰므로 이어서 돌릴 수 있다
# 결과: raw/키.png, raw/키_smile|sad|fierce|surprise|angry.png → python3 tools/mkportrait.py
cd "$(dirname "$0")"
mkdir -p raw
STYLE="anime illustration, visual novel character portrait, clean lineart, soft cel shading, vivid colors, upper body, plain pastel background, looking at viewer"
EMOS=("smile|smiling happily, cheerful big smile" "sad|looking sad, downcast eyes, small frown" "fierce|determined fierce expression, serious eyes" "surprise|surprised, wide open eyes and open mouth" "angry|angry, furrowed eyebrows, frowning mouth")
COMMON="--base-model flux2-klein-4b -q 4 --steps 4 --width 512 --height 640 --mlx-cache-limit-gb 8"
while IFS='|' read -r key seed desc; do
  [[ -z "$key" || "$key" == \#* ]] && continue
  if [ $# -gt 0 ] && [[ " $* " != *" $key "* ]]; then continue; fi
  [ -f "raw/$key.png" ] || mflux-generate-flux2 $COMMON --seed "$seed" --prompt "$STYLE, $desc" --output "raw/$key.png"
  for e in "${EMOS[@]}"; do
    name="${e%%|*}"; text="${e#*|}"
    [ -f "raw/${key}_$name.png" ] || mflux-generate-flux2-edit $COMMON --seed "$seed" --image-paths "raw/$key.png" \
      --prompt "Change only the facial expression to: $text. Keep the same character, hairstyle, clothes, pose, art style and background exactly." --output "raw/${key}_$name.png"
  done
  echo "완료: $key"
done < cast.tsv
