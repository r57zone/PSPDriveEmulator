[![EN](https://user-images.githubusercontent.com/9499881/33184537-7be87e86-d096-11e7-89bb-f3286f752bc6.png)](https://github.com/r57zone/PSPDriveEmulator/) **English** | 
[![RU](https://user-images.githubusercontent.com/9499881/27683795-5b0fbac6-5cd8-11e7-929c-057833e01fb1.png)](README.RU.md) [Русский](README.RU.md)

# PSP Drive Emulator
USB DVD drive emulator for PC, using a PSP. Mount ISO images stored on your Memory Stick and use your PSP as a virtual DVD-ROM drive on your computer.



Copy your ISO images to the `ISO_IMAGES` folder, select an image in the application, and connect the USB cable. Your computer will recognize the PSP as a DVD drive, allowing you to install operating systems (such as `Windows XP`), boot from installation discs, and run various utilities on both retro and modern PCs.

## Installation
1. Extract `PSP.Drive.Emulator.1.0.zip` to the root of your Memory Stick. If you use the `Game Categories Lite` plugin, manually move the `PSPDriveEmu` folder into the desired category.
2. Copy your ISO images to the `ISO_IMAGES` folder. If an image exceeds 4 GB, split it into smaller parts first using the `ISO Split` utility.

## Screenshots
[![Screenshots](https://github.com/user-attachments/assets/b78412b9-c1c6-4a34-853e-5517e0920f7b)](https://github.com/user-attachments/assets/3d4db54d-9025-47c7-9e1f-e5a94857db80)

## Download
>Requires a PSP with custom firmware (CFW).

**[Download](https://github.com/r57zone/PSPDriveEmulator/releases)**

## Building
Using [PSPSDK](https://github.com/pspdev/pspdev): run `make` (output is placed in `dist/`) or `make test` (runs tests on your computer).

Windows utility build command:

    x86_64-w64-mingw32-gcc -O2 -municode -static -s -o tools/isosplit.exe tools/isosplit.c -lcomdlg32

USB descriptor configuration is based on usbhostfs from PSPLINK. See driver/LICENSE-PSPLINK.txt.

## Limitations
- Read-only, single data track, 2048-byte sectors.
- The drive always reports itself as a single-layer DVD, even for dual-layer images and CD-sized images.

## Credits
- [Claude AI](https://claude.ai) — for development assistance.
- [Gemini](https://gemini.google.com/) — for icon.
- [ChatGPT](https://chatgpt.com) — for consultations.

## Feedback
`r57zone@gmail.com`