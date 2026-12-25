/* Drawing of the screens, independent of the PSP (buffer 480x272, 0xAABBGGRR) */
#ifndef UI_H
#define UI_H

#include <stdint.h>

#define UI_WIDTH  480
#define UI_HEIGHT 272
#define UI_ROWS   8

typedef struct UiItem {
    const char *name;
    unsigned int mb;
} UiItem;

typedef struct UiMount {
    const char *name;
    int connected, ejected;
    unsigned int mb_read, read_errors, usb_retries;
    unsigned int fail_sector;
    int fail_code;
} UiMount;

void ui_list(uint32_t *fb, int stride, const UiItem *(*item)(int), int count,
        int selected, int top, const char *message);
void ui_mounted(uint32_t *fb, int stride, const UiMount *m);
void ui_message(uint32_t *fb, int stride, const char *line1, const char *line2);

#endif
