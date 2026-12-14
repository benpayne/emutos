

#
# Tiny68K image
#

TINY68K_IMG = tiny68k.img

.PHONY: tiny68k
NODEP += tiny68k
tiny68k: UNIQUE = $(COUNTRY)
tiny68k: OPTFLAGS = $(STANDARD_OPTFLAGS)
tiny68k: override DEF += -DMACHINE_TINY68K
tiny68k: WITH_AES = 0
tiny68k:
	$(MAKE) DEF='$(DEF)' OPTFLAGS='$(OPTFLAGS)' UNIQUE=$(UNIQUE) WITH_AES=$(WITH_AES) emutos.img
	cp emutos.img $(TINY68K_IMG)
	@MEMBOT=$(call SHELL_SYMADDR,__end_os_stram,emutos.map);\
	echo "# RAM used: $$(($$MEMBOT)) bytes ($$(($$MEMBOT - $(MEMBOT_TOS206))) bytes more than TOS 2.06)"
	@printf "$(LOCALCONFINFO)"

#
# ROSCO_M68K Classic V2 image
#

ROSCO_V2_IMG = rosco_v2.img

.PHONY: rosco_v2
NODEP += rosco_v2
rosco_v2: UNIQUE = $(COUNTRY)
rosco_v2: OPTFLAGS = $(STANDARD_OPTFLAGS)
rosco_v2: override DEF += -DMACHINE_ROSCO_V2
rosco_v2: WITH_AES = 0
rosco_v2:
	$(MAKE) DEF='$(DEF)' OPTFLAGS='$(OPTFLAGS)' UNIQUE=$(UNIQUE) WITH_AES=$(WITH_AES) emutos.img
	cp emutos.img $(ROSCO_V2_IMG)
	@MEMBOT=$(call SHELL_SYMADDR,__end_os_stram,emutos.map);\
	echo "# RAM used: $$(($$MEMBOT)) bytes ($$(($$MEMBOT - $(MEMBOT_TOS206))) bytes more than TOS 2.06)"
	@printf "$(LOCALCONFINFO)"

#
# ROSCO_M68K revision 1.x image: serial console and SD card on the MC68901 MFP.
# ROSCODE1.BIN goes in the root directory of the SD card.
#

ROSCO_R1_BIN = ROSCODE1.BIN

.PHONY: rosco_r1
NODEP += rosco_r1
rosco_r1: UNIQUE = $(COUNTRY)
rosco_r1: OPTFLAGS = $(SMALL_OPTFLAGS)
rosco_r1: override DEF += -DMACHINE_ROSCO_R1
rosco_r1: WITH_AES = 0
rosco_r1:
	$(MAKE) DEF='$(DEF)' OPTFLAGS='$(OPTFLAGS)' UNIQUE=$(UNIQUE) WITH_AES=$(WITH_AES) emutos.img
	$(CC) -m68000 -DMACHINE_ROSCO_R1 -c rosco/stub.S -o obj/rosco_stub.o
	$(LD) -nostdlib -Wl,--oformat,binary -Wl,-Ttext,0 obj/rosco_stub.o -o $(ROSCO_R1_BIN)
	@ls -l emutos.img $(ROSCO_R1_BIN)
