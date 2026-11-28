#!/bin/zsh
# 공통 몸체·게임 내 부착 머리카락 후보 배치. 인자를 그대로 전달한다.
set -euo pipefail
SCRIPT_DIR=${0:A:h}
exec python3 "$SCRIPT_DIR/layer_batch.py" "$@"
