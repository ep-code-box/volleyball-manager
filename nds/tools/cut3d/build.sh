# 컷신용 가벼운 모델(머리 모양 × 장면 셋)과 뼈 움직임·카메라를 만들어 묶는다: zsh nds/tools/cut3d/build.sh [작업 폴더]
cd "$(dirname "$0")/../../.."; R=$PWD; T=$R/nds/tools/cut3d; W=${1:-$R/work/cut3d_build}; mkdir -p $W; B=/Applications/Blender.app/Contents/MacOS/Blender; M=$R/nds/art/model3d/player_v16.glb
# 몸과 손은 머리 모양과 상관없이 같으므로 단발(bob)에서만 굽고, 나머지는 머리와 묶은 다발만 굽는다 (mkcut3d.py 가 합친다). 앞머리는 blender/hair.py STYLES
one() { h=$1; F=; U=; E=; [ $h = bob ] && F='"body":[1080,512],"hand":[460,128],' U='"body":[660,512],"hand":[480,128],' E='"body":[200,64],'
 $B -b --factory-startup -t 1 -P $T/make_low.py -- $M $h = $W/${h}_full.blend "{$F\"head\":[340,256],\"tail\":[120,128],\"angry\":1,\"vox\":0.0032}" > $W/${h}_full.log 2>&1
 $B -b --factory-startup -t 1 -P $T/make_low.py -- $M $h = $W/${h}_bust.blend "{$U\"head\":[780,256],\"tail\":[80,128],\"angry\":1,\"zmin\":0.95,\"vox\":0.0032}" > $W/${h}_bust.log 2>&1
 $B -b --factory-startup -t 1 -P $T/make_low.py -- $M $h = $W/${h}_eye.blend "{$E\"head\":[1600,256],\"tail\":[60,64],\"angry\":1,\"zmin\":1.25}" > $W/${h}_eye.log 2>&1
 grep -h "LOWDONE\|Error" $W/${h}_*.log; }
L=(${=HAIRS:-bob short bun long braid bobcenter bobswept bunslick bunlocks ponybangs longbangs longsweep crop spiky cropback half low twin})
for k in 1 2 3 4; do (for ((i=k; i<=$#L; i+=4)); do one $L[i]; done) & done; wait      # 네 개씩 함께
[ -n "$ONLYHAIR" ] && exit
for s in $(python3 $T/jobs.py $W); do $B -b --factory-startup -t 2 -P $T/export.py -- $W/job_$s.json > $W/export_$s.log 2>&1; grep -h "Error" $W/export_$s.log; done
ls -la $W/*.json | awk '{print $5,$9}'
