# 새 모델(v16)로 DS 그림을 모두 뽑는다. 다시 실행하면 끝난 묶음은 건너뛴다
cd /Users/lastep/Code/volleyball-manager; D=$PWD/nds/art/toon_test/line_v2
xargs -P ${PAR:-2} -I{} sh -c 'n=$(basename "$1" .json); d=$(dirname "$1")/done; [ -f "$d/$n" ] && exit 0; /Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup -t 1 -P nds/tools/blender/toon.py -- "$1" > "$1.log" 2>&1; if tail -3 "$1.log" | grep -q RENDERED; then gzip -f -1 "$1.log"; touch "$d/$n"; echo "$(date +%H:%M) 완료 $n"; else echo "$(date +%H:%M) 실패 $n"; fi' _ {} < $D/jobs.txt
echo "끝: $(ls $D/done | wc -l) 묶음"
