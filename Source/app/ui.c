#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "font.h"

/* 0xRRGGBB to the PSP's 0xAABBGGRR */
#define RGB(c) (0xFF000000u | (((c) & 0xFF) << 16) | ((c) & 0xFF00) | ((c) >> 16))

#define BG          RGB(0x000000u)
#define ITEM_BG     RGB(0x3A4547u)
#define ITEM_TEXT   RGB(0xD8E1E0u)
#define SEL_BG      RGB(0xFFFFFFu)
#define SEL_TEXT    RGB(0x0A0A0Au)
#define HINT        RGB(0xD5DDDFu)
#define WINDOW_BG   RGB(0x06101Au)
#define WINDOW_TEXT RGB(0xB3BAC4u)

static uint32_t *frame;
static int line;                /* pixels per line of the buffer */

static void rect(int x, int y, int w, int h, uint32_t color)
{
    int i, j;
    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++)
            frame[j * line + i] = color;
}

/* Rectangle with slightly rounded corners */
static void box(int x, int y, int w, int h, uint32_t color)
{
    rect(x + 2, y, w - 4, h, color);
    rect(x, y + 2, 2, h - 4, color);
    rect(x + w - 2, y + 2, 2, h - 4, color);
    rect(x + 1, y + 1, 1, h - 2, color);
    rect(x + w - 2, y + 1, 1, h - 2, color);
}

static uint32_t blend(uint32_t under, uint32_t over, unsigned a)
{
    uint32_t out = 0xFF000000u;
    int s;
    for (s = 0; s < 24; s += 8) {
        unsigned u = (under >> s) & 0xFF, o = (over >> s) & 0xFF;
        out |= ((u * (255 - a) + o * a) / 255) << s;
    }
    return out;
}

/* Next character: UTF-8, anything invalid is taken as Latin-1 */
static unsigned next_char(const char **p)
{
    const unsigned char *s = (const unsigned char *)*p;
    if (s[0] >= 0xC2 && s[0] < 0xE0 && (s[1] & 0xC0) == 0x80) {
        *p += 2;
        return ((s[0] & 0x1F) << 6) | (s[1] & 0x3F);
    }
    *p += 1;
    return s[0];
}

static const Glyph *glyph(const Font *f, unsigned code)
{
    int i;
    for (i = 0; i < f->count; i++)
        if (f->glyphs[i].code == code)
            return &f->glyphs[i];
    return &f->glyphs['?' - 32];
}

static int width(const Font *f, const char *s)
{
    int w = 0;
    while (*s)
        w += glyph(f, next_char(&s))->w;
    return w;
}

static int draw(const Font *f, int x, int y, const char *s, uint32_t color)
{
    while (*s) {
        const Glyph *g = glyph(f, next_char(&s));
        int i, j;
        for (j = 0; j < f->height; j++) {
            for (i = 0; i < g->w; i++) {
                unsigned a = f->alpha[g->off + j * g->w + i];
                if (a && x + i >= 0 && x + i < UI_WIDTH && y + j >= 0 && y + j < UI_HEIGHT) {
                    uint32_t *px = &frame[(y + j) * line + x + i];
                    *px = blend(*px, color, a);
                }
            }
        }
        x += g->w;
    }
    return x;
}

/* Draws at most max pixels; longer text ends with "..." */
static void draw_fit(const Font *f, int x, int y, const char *s, int max, uint32_t color)
{
    char cut[300];
    size_t n;

    snprintf(cut, sizeof(cut) - 3, "%s", s);
    if (width(f, cut) > max) {
        n = strlen(cut);
        do {
            do
                n--;                        /* do not split a UTF-8 character */
            while (n && (cut[n] & 0xC0) == 0x80);
            strcpy(cut + n, "...");
        } while (n && width(f, cut) > max);
    }
    draw(f, x, y, cut, color);
}

static void centered(const Font *f, int y, const char *s, int max, uint32_t color)
{
    int w = width(f, s);
    if (w > max)
        draw_fit(f, (UI_WIDTH - max) / 2, y, s, max, color);
    else
        draw(f, (UI_WIDTH - w) / 2, y, s, color);
}

static void begin(uint32_t *fb, int stride)
{
    frame = fb;
    line = stride;
    rect(0, 0, UI_WIDTH, UI_HEIGHT, BG);
    centered(&font_head, 9, "PSP Drive Emulator", UI_WIDTH, ITEM_TEXT);
}

void ui_list(uint32_t *fb, int stride, const UiItem *(*item)(int), int count,
        int selected, int top, const char *message)
{
    int i;

    begin(fb, stride);
    if (!count) {
        centered(&font_body, 110, "No images found.", UI_WIDTH, ITEM_TEXT);
        centered(&font_body, 130, "Copy .iso files to ISO_IMAGES.", UI_WIDTH, ITEM_TEXT);
    }
    for (i = 0; i < UI_ROWS && top + i < count; i++) {
        const UiItem *it = item(top + i);
        int y = 36 + i * 25;
        int sel = top + i == selected;
        uint32_t text = sel ? SEL_TEXT : ITEM_TEXT;
        char size[24];

        box(20, y, 440, 22, sel ? SEL_BG : ITEM_BG);
        snprintf(size, sizeof(size), "%u MB", it->mb);
        draw_fit(&font_body, 30, y + 3, it->name, 440 - 30 - width(&font_body, size), text);
        draw(&font_body, 450 - width(&font_body, size), y + 3, size, text);
    }
    if (count > UI_ROWS) {                  /* scroll bar */
        int h = UI_ROWS * 25 - 3;
        rect(468, 36, 3, h, ITEM_BG);
        rect(468, 36 + h * top / count, 3, h * UI_ROWS / count, ITEM_TEXT);
    }
    if (message[0])
        centered(&font_body, 237, message, 460, SEL_BG);
    centered(&font_body, 254, "X: Mount     Triangle: Rescan     O: Quit", UI_WIDTH, HINT);
}

static void window(void)
{
    box(59, 37, 362, 202, ITEM_BG);        /* thin frame */
    box(60, 38, 360, 200, WINDOW_BG);
}

void ui_mounted(uint32_t *fb, int stride, const UiMount *m)
{
    char text[80];

    begin(fb, stride);
    window();
    centered(&font_title, 58, m->name, 330, ITEM_TEXT);
    centered(&font_body, 92, "Image mounted", 330, WINDOW_TEXT);
    centered(&font_body, 118, !m->connected ? "Waiting for the PC - connect the USB cable"
            : m->ejected ? "Connected to PC - disc ejected" : "Connected to PC", 340, WINDOW_TEXT);
    snprintf(text, sizeof(text), "Read: %u MB", m->mb_read);
    centered(&font_body, 138, text, 330, WINDOW_TEXT);
    snprintf(text, sizeof(text), "Read errors: %u     USB retries: %u",
            m->read_errors, m->usb_retries);
    centered(&font_body, 158, text, 340, WINDOW_TEXT);
    if (m->fail_code) {
        snprintf(text, sizeof(text), "Last error: sector %u, code 0x%08X",
                m->fail_sector, (unsigned)m->fail_code);
        centered(&font_body, 182, text, 340, WINDOW_TEXT);
    }
    centered(&font_body, 251, "Press O to cancel", 330, HINT);
}

void ui_message(uint32_t *fb, int stride, const char *line1, const char *line2)
{
    begin(fb, stride);
    window();
    centered(&font_body, 110, line1, 340, WINDOW_TEXT);
    centered(&font_body, 135, line2, 340, WINDOW_TEXT);
    centered(&font_body, 251, "Press O to quit", 330, HINT);
}
