TARGET = pspdvd
OBJS = main.o ui.o pspDvd.o kubridge.o

BUILD_PRX = 1
PSP_FW_VERSION = 661

CFLAGS = -O2 -G0 -Wall
ASFLAGS = -G0
LIBS = -lpsppower

EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = PSP Drive Emulator
PSP_EBOOT_ICON = ICON0.PNG
EXTRA_CLEAN = pspDvd.S

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak

pspDvd.S: ../driver/exports.exp
	psp-build-exports -s $<
