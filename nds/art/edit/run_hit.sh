#!/bin/bash
cd "$(dirname "$0")"
C="--base-model flux2-klein-4b -q 4 --steps 4 --width 512 --height 640 --mlx-cache-limit-gb 8 --image-paths backswing.png"
KEEP="Keep exactly the same character, face, hairstyle, orange jersey number 7, navy shorts, knee pads, shoes, cel-shaded anime art style and plain white background. Side view facing right, full body, in the air."
HIT="Change only the pose to the volleyball spike contact moment: the arm that is now bent behind her head swings forward and is fully extended straight up, slightly in front of her head, palm facing down slapping the ball downward; the other arm that is reaching forward is pulled down and bent in front of her stomach; her upper body leans forward."
FOL="Change only the pose to the spike follow-through: her hitting arm has swung down diagonally across the front of her body to her opposite hip, the other arm tucked at her side, upper body bent forward, legs extending downward preparing to land."
for s in 1 2 3; do mflux-generate-flux2-edit $C --seed $s --prompt "$HIT $KEEP" --output hit_$s.png; done
for s in 1 2; do mflux-generate-flux2-edit $C --seed $s --prompt "$FOL $KEEP" --output follow_$s.png; done
echo done
