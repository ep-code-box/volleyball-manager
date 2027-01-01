# Spike Manager (가제) — NDS 빌드 (BlocksDS)
#   make        → spike_manager.nds (경기 선수가 실시간 3D 인 롬. 2026-12-26 사용자 결정: DS 판은 3D 하나만 유지)
#   make font   → 소스에 쓰인 글자로 한글 폰트 데이터 재생성
#   make story  → story/*.txt 대본을 C 데이터로 바꾸고 폰트도 다시 만든다

export BLOCKSDS ?= /opt/wonderful/thirdparty/blocksds/core
export WONDERFUL_TOOLCHAIN ?= /opt/wonderful

NAME		:= spike_manager
GAME_TITLE	:= Spike Manager
GAME_SUBTITLE	:= Volleyball Manager v0.6.8
GAME_AUTHOR	:= prototype
GAME_ICON	:= art/icon/icon_B.png
# 아이콘: 32x32 16색, tools/mkicon.py (컨셉아트의 뒤돌아보는 얼굴)
SOURCEDIRS	:= source
# 소수 계산 함수(libgcc)를 CPU 옆 빠른 메모리(ITCM)에 둔다. 이름에 .itcm 이 든 목적 파일은 링커가 ITCM 에 넣는다
FP_ITCM		:= build/softfloat.itcm.o
LIBS		:= $(FP_ITCM) -ldswifi9 -lnds9 -lm
LIBDIRS		:= $(BLOCKSDS)/libs/dswifi $(BLOCKSDS)/libs/libnds
# 온라인 대전(source/net_ds.c): 보조 CPU 프로그램도 와이파이가 든 것으로
ARM7ELF		:= $(BLOCKSDS)/sys/arm7/main_core/arm7_dswifi_maxmod.elf

# 롬 파일 시스템: 공용 그림·초상·소리(nitrofs)와 3D 모델(nitrofs_3d, 재료는 tools/mk3d.py)
DEFINES		:= -DM3D
NITROFSDIR	:= nitrofs nitrofs_3d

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

$(ROM): nitrofs/spr_lz.bin nitrofs/portrait.bin nitrofs_3d/cutstrip.bin
# 컷신 모델의 삼각형을 띠로 보내는 차례표: 모델(cut3d.bin)이 바뀌면 다시 만든다
nitrofs_3d/cutstrip.bin: nitrofs_3d/cut3d.bin tools/mkcutstrip.py source/look.h
	python3 tools/mkcutstrip.py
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
