# Spike Manager (가제) — NDS 빌드 (BlocksDS)
#   make        → spike_manager.nds
#   make font   → 소스에 쓰인 글자로 한글 폰트 데이터 재생성

export BLOCKSDS ?= /opt/wonderful/thirdparty/blocksds/core
export WONDERFUL_TOOLCHAIN ?= /opt/wonderful

NAME		:= spike_manager
GAME_TITLE	:= Spike Manager
GAME_SUBTITLE	:= Volleyball Manager
GAME_AUTHOR	:= prototype
SOURCEDIRS	:= source
LIBS		:= -lnds9 -lm

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile

.PHONY: font
font:
	python3 tools/mkfont.py
