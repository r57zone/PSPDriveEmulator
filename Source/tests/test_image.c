/* Test geteilter Images mit Dateien im Speicher */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../driver/image.h"

#define TOTAL (100 * 2048)

static unsigned char disc[TOTAL], out[TOTAL];
static int64_t part_start[8], part_len[8];
static int parts, split, open_fds, fail_next;

static int t_open(const char *path)
{
    int n = 0;
    if (split)
        n = atoi(path + strlen(path) - 3) - 1;
    if (n < 0 || n >= parts)
        return -1;
    open_fds++;
    return n;
}
static void t_close(int fd) { (void)fd; open_fds--; }
static int64_t t_size(int fd) { return part_len[fd]; }
static int t_read(int fd, int64_t pos, void *p, int n)
{
    if (fail_next) {
        fail_next--;
        return -1;
    }
    assert(pos >= 0 && pos + n <= part_len[fd]);
    memcpy(p, disc + part_start[fd] + pos, n);
    return 0;
}
static void t_wait(void) { }
static const ImageFs fs = { t_open, t_close, t_size, t_read, t_wait };

static void layout(int count, const int *sectors)
{
    int i;
    int64_t pos = 0;
    parts = count;
    for (i = 0; i < count; i++) {
        part_start[i] = pos;
        part_len[i] = sectors[i] * 2048;
        pos += part_len[i];
    }
}

/* Zwei Teile zu 4.000.000.000 Bytes: stimmen die 64-Bit-Positionen? */
static int64_t big_pos;
static int big_fd;
static int b_open(const char *path) { return atoi(path + strlen(path) - 3) <= 2 ? atoi(path + strlen(path) - 3) : -1; }
static void b_close(int fd) { (void)fd; }
static int64_t b_size(int fd) { return fd == 1 ? 4000000000LL : 3000000000LL; }
static int b_read(int fd, int64_t pos, void *p, int n) { big_fd = fd; big_pos = pos; memset(p, 0, n); return 0; }
static const ImageFs big = { b_open, b_close, b_size, b_read, t_wait };

static void test_big(void)
{
    static unsigned char buf[2048];
    Image img;
    assert(image_open(&img, &big, "x.iso.001") == 0 && img.sectors == 3417968);
    assert(image_read(&img, 1953124, buf, 2048) == 0 && big_fd == 1 && big_pos == 3999997952LL);
    assert(image_read(&img, 3417967, buf, 2048) == 0 && big_fd == 2 && big_pos == 2999996416LL);
    image_close(&img);
}

int main(void)
{
    static const int three[3] = { 40, 40, 20 }, two[2] = { 40, 40 };
    Image img;
    uint32_t lba, n;
    int i;

    for (i = 0; i < TOTAL; i++)
        disc[i] = i * 7 + i / 2048;
    disc[16 * 2048] = 1;
    memcpy(disc + 16 * 2048 + 1, "CD001", 5);
    memcpy(disc + 16 * 2048 + 80, "\x64\0\0\0", 4);      /* 100 Sektoren */

    split = 1;
    layout(3, three);
    assert(image_open(&img, &fs, "x.iso.001") == 0 && img.parts == 3 && img.sectors == 100);
    for (lba = 0; lba < 100; lba++)
        for (n = 1; n <= 32 && lba + n <= 100; n++) {
            assert(image_read(&img, lba, out, n * 2048) == 0);
            assert(!memcmp(out, disc + lba * 2048, n * 2048));
        }
    assert(image_read(&img, 99, out, 4096) == -1);
    fail_next = 3;
    assert(image_read(&img, 39, out, 4096) == 0 && !memcmp(out, disc + 39 * 2048, 4096));
    assert(img.fail_code == 0);
    fail_next = 6;                                       /* dauerhafter Fehler */
    assert(image_read(&img, 50, out, 2048) == -1 && img.fail_lba == 50 && img.fail_code == -1);
    image_close(&img);
    assert(open_fds == 0);

    layout(2, two);                                       /* letzter Teil fehlt */
    assert(image_open(&img, &fs, "x.iso.001") == IMAGE_ERR_PARTS && open_fds == 0);

    split = 0;
    layout(1, (const int[1]){ 100 });
    assert(image_open(&img, &fs, "x.iso") == 0 && img.parts == 0 && img.sectors == 100);
    image_close(&img);
    parts = 0;
    assert(image_open(&img, &fs, "x.iso") == IMAGE_ERR_OPEN && open_fds == 0);
    test_big();
    puts("Image-Tests bestanden.");
    return 0;
}
