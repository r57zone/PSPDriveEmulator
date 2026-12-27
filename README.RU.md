[![EN](https://user-images.githubusercontent.com/9499881/33184537-7be87e86-d096-11e7-89bb-f3286f752bc6.png)](https://github.com/r57zone/PSPDriveEmulator/) [English](https://github.com/r57zone/PSPDriveEmulator/) | ![RU](https://user-images.githubusercontent.com/9499881/27683795-5b0fbac6-5cd8-11e7-929c-057833e01fb1.png) **Русский**

# PSP Drive Emulator
Эмулятор USB DVD-привода для ПК, с помощью PSP. Подключайте ISO-образы с карты памяти Memory Stick и используйте PSP в качестве виртуального DVD-ROM на компьютере.



Скопируйте нужные образы в папку `ISO_IMAGES`, выберите один из них в программе и подключите USB-кабель. Компьютер распознает PSP как DVD-привод, с которого можно устанавливать операционные системы (например, `Windows XP`), загружать установочные диски и запускать различные утилиты на ретро и современных ПК.

## Установка
1. Распакуйте архив `PSP.Drive.Emulator.1.0.zip` в корень карты памяти. Если вы используете плагин `Game Categories Lite`, переместите папку `PSPDriveEmu` в нужную категорию вручную.
2. Скопируйте ISO-образы в папку `ISO_IMAGES`. Если размер образа превышает 4 ГБ, предварительно разделите его на части с помощью утилиты `ISO Split`.

## Скриншоты
[![Скриншот](https://github.com/user-attachments/assets/b78412b9-c1c6-4a34-853e-5517e0920f7b)](https://github.com/user-attachments/assets/3d4db54d-9025-47c7-9e1f-e5a94857db80)

## Загрузка
>Требуется PSP с кастомной прошивкой

**[Загрузить](https://github.com/r57zone/PSPDriveEmulator/releases)**

## Сборка
С [PSPSDK](https://github.com/pspdev/pspdev): `make` (результат в `dist/`), `make test` (тесты на компьютере). Утилита для Windows:

    x86_64-w64-mingw32-gcc -O2 -municode -static -s -o tools/isosplit.exe tools/isosplit.c -lcomdlg32

Настройка USB-дескрипторов основана на usbhostfs из PSPLINK, см. `driver/LICENSE-PSPLINK.txt`.

## Ограничения
- Только чтение, одна дорожка данных, секторы по 2048 байт.
- Привод всегда сообщает об однослойном DVD, даже для двухслойных образов и образов размером с CD.

## Благодарности
- [Claude AI](https://claude.ai) — за разработку.
- [Gemini](https://gemini.google.com/) — за иконку.
- [ChatGPT](https://chatgpt.com) — за консультации.

## Обратная связь
`r57zone@gmail.com`