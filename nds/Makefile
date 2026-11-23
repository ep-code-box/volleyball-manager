# Spike Manager (가제) — NDS 빌드 (BlocksDS)
#   make        → spike_manager.nds
#   make font   → 소스에 쓰인 글자로 한글 폰트 데이터 재생성
#   make story  → story/*.txt 대본을 C 데이터로 바꾸고 폰트도 다시 만든다

export BLOCKSDS ?= /opt/wonderful/thirdparty/blocksds/core
export WONDERFUL_TOOLCHAIN ?= /opt/wonderful

NAME		:= spike_manager
GAME_TITLE	:= Spike Manager
GAME_SUBTITLE	:= Volleyball Manager
GAME_AUTHOR	:= prototype
SOURCEDIRS	:= source
LIBS		:= -lnds9 -lm

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile

.PHONY: font story
font:
	python3 tools/mkfont.py

story:
	python3 tools/mkcut.py
	python3 tools/mkportrait.py
	python3 tools/mkstory.py
	python3 tools/mkfont.py
