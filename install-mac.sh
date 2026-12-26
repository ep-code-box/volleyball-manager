#!/bin/bash
# 스파이크 매니저 맥 설치: 맥 파일이 있는 가장 최신 릴리스를 받아 응용 프로그램 폴더에 넣고 실행한다.
#   curl -fsSL https://raw.githubusercontent.com/ep-code-box/volleyball-manager/main/install-mac.sh | bash
# 브라우저로 받으면 macOS 가 '인터넷에서 받음' 표시를 붙여 "열 수 없음" 경고가 뜨지만,
# 터미널(curl)로 받으면 그 표시가 없어서 바로 열린다. (공증 받지 않은 앱이라 이 방법을 쓴다)
set -euo pipefail

REPO="ep-code-box/volleyball-manager"
APP="Spike Manager.app"
DEST="${DEST:-/Applications}"
[ -w "$DEST" ] || { DEST="$HOME/Applications"; mkdir -p "$DEST"; }

# 안드로이드만 올린 릴리스도 있어서, 맥 파일이 붙은 것 중 가장 앞(최신)의 것을 고른다. TAG 로 버전을 정할 수도 있다.
if [ -z "${TAG:-}" ]; then
  LIST="$(curl -fsSL "https://api.github.com/repos/$REPO/releases?per_page=30")"
  TAG="$(printf '%s\n' "$LIST" | sed -n 's/.*"browser_download_url".*\/download\/\([^/]*\)\/SpikeManager_.*_mac\.zip".*/\1/p' | sed -n 1p)"
fi
[ -n "$TAG" ] || { echo "최신 버전을 찾지 못했습니다."; exit 1; }
URL="https://github.com/$REPO/releases/download/$TAG/SpikeManager_${TAG}_mac.zip"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
echo "스파이크 매니저 $TAG 받는 중..."
curl -fL --progress-bar "$URL" -o "$TMP/spike.zip"
unzip -q "$TMP/spike.zip" -d "$TMP/x"
[ -d "$TMP/x/$APP" ] || { echo "압축 파일에 앱이 없습니다."; exit 1; }

rm -rf "$DEST/$APP"
mv "$TMP/x/$APP" "$DEST/"
xattr -dr com.apple.quarantine "$DEST/$APP" 2>/dev/null || true   # 혹시 붙어 있으면 뗀다
echo "설치 완료: $DEST/$APP"
[ "${NO_OPEN:-}" = "1" ] || open "$DEST/$APP"
