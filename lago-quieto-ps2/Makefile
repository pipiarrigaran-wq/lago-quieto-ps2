# Lago Quieto - PlayStation 2
# Requiere el toolchain ps2dev (PS2DEV/PS2SDK/GSKIT definidos). Ver README.md
EE_BIN = LAGOQUIETO.ELF
EE_OBJS = src/main_ps2.o src/game.o src/mixer.o src/script_data.o src/texts.o src/blobs.o src/audsrv_irx.o

GSKIT ?= $(PS2DEV)/gsKit
EE_INCS += -I$(GSKIT)/include -I$(PS2SDK)/ports/include
EE_LDFLAGS += -L$(GSKIT)/lib -L$(PS2SDK)/ports/lib
EE_LIBS += -lgskit -ldmakit -lpad -laudsrv -lpatches -lm -ldebug
EE_CFLAGS += -O2 -G0 -ffast-math -Wno-unused-function
EE_ASFLAGS += -I.

all: $(EE_BIN)

src/audsrv_irx.c: $(PS2SDK)/iop/irx/audsrv.irx
	$(PS2SDK)/bin/bin2c $< $@ audsrv_irx

src/blobs.o: src/blobs.S assets/assets.bin assets/audio.bin
	$(EE_CC) -c -I. -o $@ src/blobs.S

clean:
	rm -f $(EE_BIN) src/*.o src/audsrv_irx.c

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
