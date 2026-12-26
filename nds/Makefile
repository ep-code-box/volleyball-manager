# Spike Manager (가제) — NDS 빌드 (BlocksDS)
#   make        → spike_manager.nds (선수 그림은 롬 파일 시스템 nitrofs/spr_lz.bin 에서 읽는다)
#   make SPR_IN_RAM=1 → 예전처럼 선수 그림을 실행 메모리에 올린 롬 (롬 파일 시스템을 못 여는 실행기용)
#   make font   → 소스에 쓰인 글자로 한글 폰트 데이터 재생성
#   make story  → story/*.txt 대본을 C 데이터로 바꾸고 폰트도 다시 만든다

export BLOCKSDS ?= /opt/wonderful/thirdparty/blocksds/core
export WONDERFUL_TOOLCHAIN ?= /opt/wonderful

NAME		:= spike_manager
GAME_TITLE	:= Spike Manager
GAME_SUBTITLE	:= Volleyball Manager v0.5.3
GAME_AUTHOR	:= prototype
GAME_ICON	:= art/icon/icon_B.png
# 아이콘: 32x32 16색, tools/mkicon.py (컨셉아트의 뒤돌아보는 얼굴)
SOURCEDIRS	:= source
# 소수 계산 함수(libgcc)를 CPU 옆 빠른 메모리(ITCM)에 둔다. 이름에 .itcm 이 든 목적 파일은 링커가 ITCM 에 넣는다
FP_ITCM		:= build/softfloat.itcm.o
LIBS		:= $(FP_ITCM) -lnds9 -lm

# v0.3 2단계 (docs/PLAN_v0.3.0.md 축 B): 선수 그림 0.94MB 를 실행 메모리 밖으로
ifeq ($(SPR_IN_RAM),1)
DEFINES		:= -DSPR_IN_RAM
else
NITROFSDIR	:= nitrofs
endif

# 3D 모델 동작 시험판: make M3D=1 → spike_manager_3d.nds (재료는 tools/mk3d.py)
ifeq ($(M3D),1)
NAME		:= spike_manager_3d
DEFINES		:= -DM3D
NITROFSDIR	:= nitrofs nitrofs_3d
endif

ifeq ($(SAVETEST),1)
DEFINES		+= -DSAVETEST
endif

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile

# 정식 게임처럼 고유 코드를 단다. 실행기(휴대기의 에뮬레이터·melonDS)는 코드가 #### 이면 자작 롬으로 보고 저장 칩을 붙이지 않는다 (2026-12-23 휴대기 확인).
# DSi 겸용 표시(unit code 2)도 끈다: 남아 있으면 melonDS 가 롬 파일 시스템 읽기를 막는다. 자작 롬 표시가 필요하면 make CART=0
CART		?= 1
ifeq ($(CART),1)
NDSTOOL_ARGS	+= -g SPKM EP SPIKEMANAGER -uc 0
endif

$(ELF): $(FP_ITCM)
$(FP_ITCM): tools/softfloat_itcm.sh
	@sh tools/softfloat_itcm.sh $(CC) $@

ifneq ($(SPR_IN_RAM),1)
$(ROM): nitrofs/spr_lz.bin nitrofs/portrait.bin
endif
nitrofs/spr_lz.bin: source/sprite_data.c tools/mksprite_bin.py
	python3 tools/mksprite_bin.py
# 초상은 롬 파일 시스템에서 읽는다(source/portrait.c). 생성물이 레포에 없어도 빌드에서 복원한다
nitrofs/portrait.bin: source/portrait_data.c tools/mkportrait_bin.py
	python3 tools/mkportrait_bin.py

.PHONY: font story
font:
	python3 tools/mkfont.py

story:
	python3 tools/mkcut.py
	python3 tools/mkportrait.py
	python3 tools/mkstory.py
	python3 tools/mkfont.py
