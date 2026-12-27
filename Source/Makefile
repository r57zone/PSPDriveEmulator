# Builds driver and application and creates the folder for the Memory Stick
all:
	$(MAKE) -C driver
	$(MAKE) -C app
	mkdir -p dist/PSP/GAME/PSPDVD dist/ISO_IMAGES
	cp app/EBOOT.PBP driver/usbcdrom.prx dist/PSP/GAME/PSPDVD/

test:
	cc -Wall -Wextra -fsanitize=address,undefined -o tests/test_scsi tests/test_scsi.c driver/scsi.c
	./tests/test_scsi
	cc -Wall -Wextra -fsanitize=address,undefined -o tests/test_bot tests/test_bot.c driver/bot.c driver/scsi.c
	./tests/test_bot
	cc -Wall -Wextra -fsanitize=address,undefined -o tests/test_image tests/test_image.c driver/image.c
	./tests/test_image

clean:
	$(MAKE) -C driver clean
	$(MAKE) -C app clean
	rm -rf dist tests/test_scsi tests/test_bot tests/test_image

.PHONY: all test clean
