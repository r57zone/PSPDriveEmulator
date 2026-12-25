TARGET = usbcdrom
OBJS = main.o bot.o image.o scsi.o exports.o
PRX_EXPORTS = exports.exp

BUILD_PRX = 1
USE_KERNEL_LIBS = 1
PSP_FW_VERSION = 661

CFLAGS = -Os -G0 -Wall -fno-builtin-printf
LIBS = -lpspusbbus_driver -lpspusb_driver

PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build_prx.mak
