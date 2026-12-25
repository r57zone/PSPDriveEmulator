/* PSP Drive Emulator: ISO-Image auswaehlen und als USB-DVD-Laufwerk bereitstellen */
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <psppower.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "../common/pspdvd.h"
#include "ui.h"

PSP_MODULE_INFO("PSPDriveEmulator", PSP_MODULE_USER, 1, 0);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);

SceUID kuKernelLoadModule(const char *path, int flags, SceKernelLMOption *option);

#define MAX_IMAGES 256
#define ROWS UI_ROWS

typedef struct Image {
    char name[256];         /* Anzeige */
    char file[256];         /* Datei bzw. erster Teil */
    unsigned int mb;
} Image;

static Image images[MAX_IMAGES];
static int image_count;
static char image_dir[32] = "ms0:/ISO_IMAGES";
static volatile int running = 1;

static int exit_callback(int a, int b, void *c)
{
    running = 0;
    return 0;
}

static int callback_thread(SceSize args, void *argp)
{
    int id = sceKernelCreateCallback("exit", exit_callback, NULL);
    sceKernelRegisterExitCallback(id);
    sceKernelSleepThreadCB();
    return 0;
}

static int by_name(const void *a, const void *b)
{
    return strcasecmp(((const Image *)a)->name, ((const Image *)b)->name);
}

/* Groesse aller Teile eines geteilten Images (Pfad endet auf .001) */
static unsigned long long split_size(const char *first)
{
    unsigned long long total = 0;
    char path[320];
    SceIoStat st;
    int i;

    snprintf(path, sizeof(path), "%s", first);
    for (i = 1; i <= 32; i++) {
        snprintf(path + strlen(path) - 3, 4, "%03d", i);
        memset(&st, 0, sizeof(st));
        if (sceIoGetstat(path, &st) < 0)
            break;
        total += st.st_size;
    }
    return total;
}

static int ends_with(const char *name, const char *suffix)
{
    size_t len = strlen(name), n = strlen(suffix);
    return len > n && !strcasecmp(name + len - n, suffix);
}

static void scan_images(void)
{
    SceIoDirent entry;
    SceUID dir = sceIoDopen(image_dir);

    image_count = 0;
    if (dir < 0) {
        sceIoMkdir(image_dir, 0777);
        return;
    }
    memset(&entry, 0, sizeof(entry));
    while (image_count < MAX_IMAGES && sceIoDread(dir, &entry) > 0) {
        int split = ends_with(entry.d_name, ".iso.001");
        if (!FIO_S_ISDIR(entry.d_stat.st_mode) && (split || ends_with(entry.d_name, ".iso"))) {
            Image *img = &images[image_count++];
            unsigned long long size = entry.d_stat.st_size;
            snprintf(img->file, sizeof(img->file), "%s", entry.d_name);
            snprintf(img->name, sizeof(img->name), "%s", entry.d_name);
            if (split) {
                char path[320];
                img->name[strlen(img->name) - 4] = '\0';     /* ".001" ausblenden */
                snprintf(path, sizeof(path), "%s/%s", image_dir, entry.d_name);
                size = split_size(path);
            }
            img->mb = (unsigned int)(size >> 20);
        }
        memset(&entry, 0, sizeof(entry));
    }
    sceIoDclose(dir);
    qsort(images, image_count, sizeof(Image), by_name);
}

/* Doppelpuffer: unsichtbar zeichnen, dann umschalten (kein Flackern) */
#define VRAM        0x44000000
#define BUFFER_SIZE 0x88000             /* 512 x 272 x 4 Byte */
#define STRIDE      512

static int back = 1;

static uint32_t *buffer(void)
{
    return (uint32_t *)(VRAM + back * BUFFER_SIZE);
}

static void present(void)
{
    sceDisplaySetFrameBuf(buffer(), STRIDE,
            PSP_DISPLAY_PIXEL_FORMAT_8888, PSP_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    back ^= 1;
}

static const UiItem *list_item(int index)
{
    static UiItem item;
    item.name = images[index].name;
    item.mb = images[index].mb;
    return &item;
}

static void draw_list(int selected, int top, const char *message)
{
    ui_list(buffer(), STRIDE, list_item, image_count, selected, top, message);
    present();
}

/* Liefert die neu gedrueckten Tasten */
static unsigned int pressed(void)
{
    static unsigned int last = ~0u;
    SceCtrlData pad;
    unsigned int now, fresh;

    sceCtrlPeekBufferPositive(&pad, 1);
    now = pad.Buttons;
    fresh = now & ~last;
    last = now;
    return fresh;
}

static void wait_frame(void)
{
    scePowerTick(PSP_POWER_TICK_SUSPEND);
    sceDisplayWaitVblankStart();
}

static void mounted_screen(const Image *img)
{
    DvdStatus st;
    int frame = 0;

    while (running) {
        if (pressed() & PSP_CTRL_CIRCLE)
            break;
        if (frame++ % 30 == 0 && dvdGetStatus(&st) >= 0) {
            UiMount m = { img->name, st.connected, st.ejected, st.kb_read >> 10,
                          st.errors, st.usb_retries, st.fail_sector, st.fail_code };
            ui_mounted(buffer(), STRIDE, &m);
            present();
        }
        wait_frame();
    }
    dvdStop();
}

int main(int argc, char *argv[])
{
    int selected = 0, top = 0, redraw = 1, status;
    char module_path[256], message[96] = "";
    char *slash;
    SceUID module, thread;

    thread = sceKernelCreateThread("callbacks", callback_thread, 0x11, 0x1000, 0, NULL);
    if (thread >= 0)
        sceKernelStartThread(thread, 0, NULL);
    sceDisplaySetMode(PSP_DISPLAY_MODE_LCD, UI_WIDTH, UI_HEIGHT);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);

    /* Treiber liegt neben der EBOOT.PBP; auf der PSP Go heisst der Speicher ef0: */
    snprintf(module_path, sizeof(module_path), "%s", argc > 0 ? argv[0] : "");
    if (!strncmp(module_path, "ef0:", 4))
        memcpy(image_dir, "ef0:", 4);
    slash = strrchr(module_path, '/');
    if (slash)
        slash[1] = '\0';
    strncat(module_path, "usbcdrom.prx", sizeof(module_path) - strlen(module_path) - 1);

    module = kuKernelLoadModule(module_path, 0, NULL);
    if (module >= 0)
        module = sceKernelStartModule(module, 0, NULL, &status, NULL) < 0 ? -1 : module;
    if (module < 0 || status != 0) {
        char text[64];
        snprintf(text, sizeof(text), "Error 0x%08X / %d", module, status);
        ui_message(buffer(), STRIDE, "Driver failed to load", text);
        present();
        while (running && !(pressed() & PSP_CTRL_CIRCLE))
            wait_frame();
        sceKernelExitGame();
        return 0;
    }

    scan_images();
    while (running) {
        unsigned int keys = pressed();

        if (keys & PSP_CTRL_CIRCLE)
            break;
        if (keys & PSP_CTRL_UP)
            selected--, redraw = 1;
        if (keys & PSP_CTRL_DOWN)
            selected++, redraw = 1;
        if (keys & PSP_CTRL_LEFT)
            selected -= ROWS, redraw = 1;
        if (keys & PSP_CTRL_RIGHT)
            selected += ROWS, redraw = 1;
        if (keys & PSP_CTRL_TRIANGLE) {
            scan_images();
            message[0] = '\0';
            redraw = 1;
        }
        if (selected >= image_count)
            selected = image_count - 1;
        if (selected < 0)
            selected = 0;
        if (selected < top)
            top = selected;
        if (selected >= top + ROWS)
            top = selected - ROWS + 1;

        if ((keys & PSP_CTRL_CROSS) && image_count) {
            char path[320];
            int ret;
            snprintf(path, sizeof(path), "%s/%s", image_dir, images[selected].file);
            ret = dvdStart(path);
            if (ret == -3) {
                snprintf(message, sizeof(message), "Image parts are missing");
            } else if (ret < 0) {
                snprintf(message, sizeof(message), "Mount failed (0x%08X)", ret);
            } else {
                message[0] = '\0';
                mounted_screen(&images[selected]);
            }
            redraw = 1;
        }

        if (redraw) {
            draw_list(selected, top, message);
            redraw = 0;
        }
        wait_frame();
    }

    dvdStop();
    sceKernelStopModule(module, 0, NULL, &status, NULL);
    sceKernelUnloadModule(module);
    sceKernelExitGame();
    return 0;
}
