#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

include $(DEVKITARM)/ds_rules

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# INCLUDES is a list of directories containing extra header files
#---------------------------------------------------------------------------------
TARGET		:=	$(shell basename $(CURDIR))
GAME_TITLE	:=	Cosmic Hex
GAME_SUBTITLE1	:=	A hex trading game in space
GAME_SUBTITLE2	:=	SAKBox
BUILD		:=	build
# The sources are staged from their own packages by the Bazel rule
# (extra_srcs in BUILD), as the 3DS's (../3ds) with the DS's scene backend
# The libraries' folders come from the Bazel rule (SAKBOX_SOURCES and
# SAKBOX_INCLUDES: every staged folder with sources, every staged include
# folder), so a library added in BUILD needs nothing here. Of Cyclone's
# demos' files, staged with it, the dice use ImpactKnocks (their hits, to
# sound).
SOURCES		:=	$(SAKBOX_SOURCES)
INCLUDES	:=	include build assets third_party cyclone/src/demos $(SAKBOX_INCLUDES)

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
# ARM instructions rather than devkitPro's usual Thumb: Thumb on the ARM9 has
# no 32 x 32 -> 64-bit multiply, which every fixed-point multiply needs, so
# each was a library call. ARM made the ragdoll's steps 2.8 times as fast.
ARCH	:=	-march=armv5te -mtune=arm946e-s -marm

# Link-time optimisation (-flto) over the whole program but the hot
# folders below: the linker's own --gc-sections (calico's ds9.specs) drops
# only sections nothing refers to, where LTO sees the whole program at once,
# so it drops what's unused within a section and code inlined everywhere.
CFLAGS	:=	-g -Wall -O2 -ffunction-sections -fdata-sections -flto\
			$(ARCH)

CFLAGS	+=	$(INCLUDE) -DARM9
# A debug build (bazel build -c dbg): see //projects/scratchpadd/debug_log
CFLAGS	+=	$(if $(SAKBOX_DEBUG),-DSAKBOX_DEBUG)
# Release builds without asserts (BlocksDS, "Optimizing code": define
# NDEBUG)
CFLAGS	+=	$(if $(SAKBOX_DEBUG),,-DNDEBUG)
# The build's defines (//tools/devkitpro: the app's name and title, and a
# target's `defines`)
CFLAGS	+=	$(SAKBOX_DEFINES)
# Cyclone (the physics dice) in Q16.16 fixed point (flexmath's FlexPoint16,
# see precision.h), as the DS ragdoll: the DS has no floating-point
# hardware, so float was all done in software; fixed point is integer
# arithmetic, with the DS's hardware divider and square root
CFLAGS	+=	-DCYCLONE_FLEX_POINT16

# ScratchPadd needs RTTI (each message's type) and exceptions (a control of
# the wrong type), so unlike devkitPro's template this keeps both
CXXFLAGS	:= $(CFLAGS) -std=gnu++26

ASFLAGS	:=	-g $(ARCH)
LDFLAGS	=	-specs=ds_arm9.specs -g $(ARCH) -flto=auto -Wl,-Map,$(notdir $*.map)

#---------------------------------------------------------------------------------
# any extra libraries we wish to link with the project
#---------------------------------------------------------------------------------
LIBS	:= -lfat -lnds9 # libfat: the SD card, for a debug build's log


#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:=	$(LIBNDS)

#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
BINFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.bin)))

#---------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
#---------------------------------------------------------------------------------
	export LD	:=	$(CC)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
	export LD	:=	$(CXX)
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

export OFILES	:=	$(BINFILES:.bin=.o) \
					$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
					-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: $(BUILD) clean

#---------------------------------------------------------------------------------
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).elf $(TARGET).nds $(TARGET).ds.gba


#---------------------------------------------------------------------------------
else

DEPENDS	:=	$(OFILES:.o=.d)

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT).nds	: 	$(OUTPUT).elf
$(OUTPUT).elf	:	$(OFILES) hot_in_itcm.stamp

#---------------------------------------------------------------------------------
# Code marked [[gnu::hot]] (Cyclone's resolver: its work each sub-step) runs
# from ITCM, the ARM9's 32 KB of fast instruction memory: before linking,
# each object's hot sections (.text.hot.*) are renamed .itcm, which
# devkitPro's linker script places there. From main RAM, which is slow to
# read, the hot code is more than the instruction cache holds.
#---------------------------------------------------------------------------------
hot_in_itcm.stamp	:	$(OFILES)
	@for object in $(OFILES); do \
		renames=$$($(PREFIX)objdump -h $$object | \
			awk '$$2 ~ /^\.text\.hot\./ { printf " --rename-section %s=.itcm", $$2 }'); \
		[ -z "$$renames" ] || $(OBJCOPY) $$renames $$object; \
	done
	@touch $@

#---------------------------------------------------------------------------------
# The screens drawn only when they change (the title's menus and setup, How
# to play, the settings, the results, joining and the lobby), a turn's line
# in the log (TurnLog, once a turn) and the self-playing builds' player
# (ScriptedPlayer, an input every half second) are compiled for size: none
# is hot, and the program is near the most a DS loads (the linker's region
# lma9, 2.5 MB), the self-playing builds within a few hundred bytes of it.
#---------------------------------------------------------------------------------
FOR_SIZE	:=	HowToPlay.o StartMenu.o MenuPicture.o SettingsScreen.o ResultsScreen.o \
				PeopleScreen.o PassScreen.o MenuScreens.o PlayerNames.o Seating.o \
				TableSnapshot.o ScriptedPlayer.o JoinScreen.o LobbyScreen.o TurnLog.o
$(FOR_SIZE)	:	CXXFLAGS += -Os

#---------------------------------------------------------------------------------
# The rules (the bots' search runs through them) and Cyclone's physics are
# compiled without LTO, as they were: their [[gnu::hot]] code is renamed into
# ITCM above, which needs real sections in their objects (an LTO object
# holds the compiler's own form until the link), and the bots' speed was
# measured on a DS Lite as compiled that way.
#---------------------------------------------------------------------------------
OUT_OF_LTO	:=	$(foreach dir,$(filter %/cosmic_hex/rules/src %/cyclone/src,$(VPATH)),\
				$(patsubst %.cpp,%.o,$(notdir $(wildcard $(dir)/*.cpp))))
$(OUT_OF_LTO)	:	CXXFLAGS += -fno-lto

#---------------------------------------------------------------------------------
%.o	:	%.bin
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	$(bin2o)


-include $(DEPENDS)

#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------
