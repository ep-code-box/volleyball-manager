#!/bin/zsh
# 두 번 누르면 소리 작업실이 켜지고 브라우저가 열린다. 이 창을 닫으면 꺼진다
cd "$(dirname "$0")"
(sleep 2; open "http://localhost:8765") &
exec ~/Code/tts_qwen/venv/bin/python nds/tools/soundlab/server.py
