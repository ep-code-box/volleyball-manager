#!/usr/bin/env bash
# 비공개 레포 -> 릴리즈(공개) 레포 단방향 싱크.
# 3D 모델 원본(.glb/.vroid/.npz 등)과 model3d 작업 폴더, .claude, .github는 제외한다.
# 공개 레포의 install-mac.sh와 media/는 보존한다.
# 사용법: PUBLIC_SYNC_TOKEN=<토큰> bash tools/sync_public.sh
set -euo pipefail

PUBLIC_REPO="${PUBLIC_REPO:-ep-code-box/volleyball-manager-releases}"
: "${PUBLIC_SYNC_TOKEN:?PUBLIC_SYNC_TOKEN 환경변수가 필요합니다}"

SRC="$(git rev-parse --show-toplevel)"
SHORT="$(git -C "$SRC" rev-parse --short HEAD)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

git clone -q --depth 1 \
  "${PUBLIC_REPO_URL:-https://x-access-token:${PUBLIC_SYNC_TOKEN}@github.com/${PUBLIC_REPO}.git}" "$WORK/public"
mkdir "$WORK/tree"
git -C "$SRC" archive HEAD | tar -x -C "$WORK/tree"

# 모델 원본·내부 폴더 제외
rm -rf "$WORK/tree/nds/art/model3d" "$WORK/tree/.claude" "$WORK/tree/.github"
find "$WORK/tree" -type f \( -iname '*.glb' -o -iname '*.gltf' -o -iname '*.vroid' \
  -o -iname '*.blend' -o -iname '*.fbx' -o -iname '*.npz' \) -delete

# 공개 레포에서 보존 대상(install-mac.sh, media/)만 남기고 기존 파일 제거
cd "$WORK/public"
git ls-files -z | while IFS= read -r -d '' f; do
  case "$f" in
    install-mac.sh|media/*) ;;
    *) rm -f "$f" ;;
  esac
done
find . -path ./.git -prune -o -type d -empty -print | sort -r | xargs -r rmdir 2>/dev/null || true

cp -a "$WORK/tree/." "$WORK/public/"

# README에 다운로드 안내가 없으면 덧붙인다
if ! grep -q "Releases" README.md 2>/dev/null; then
  cat >> README.md <<'EOF'

## 다운로드

빌드된 배포 파일(NDS·맥·윈도우)은 이 레포의 [Releases](../../releases)에서 받을 수 있습니다.
소스에는 3D 모델 원본이 포함되어 있지 않습니다.
EOF
fi

git config user.name "public-sync"
git config user.email "public-sync@users.noreply.github.com"
git add -A
if git diff --cached --quiet; then
  echo "변경 없음, 싱크 생략"
  exit 0
fi
git commit -q -m "Sync source from private repo ($SHORT, models excluded)"
git push -q origin HEAD:main
echo "공개 레포 싱크 완료: ${PUBLIC_REPO} ($SHORT)"
