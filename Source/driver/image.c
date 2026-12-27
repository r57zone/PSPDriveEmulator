#include <string.h>
#include "image.h"

#define SECTOR 2048

/* Sets the extension .001, .002, ... for part index (from 0) */
static void part_path(Image *img, int index)
{
    char *digits;
    int n = index + 1;

    if (!img->parts)
        return;
    digits = img->path + strlen(img->path) - 3;
    digits[0] = '0' + n / 100;
    digits[1] = '0' + n / 10 % 10;
    digits[2] = '0' + n % 10;
}

static int select_part(Image *img, int index)
{
    if (img->fd >= 0 && img->current == index)
        return 0;
    if (img->fd >= 0)
        img->fs->close(img->fd);
    part_path(img, index);
    img->current = index;
    img->fd = img->fs->open(img->path);
    return img->fd < 0 ? -1 : 0;
}

void image_close(Image *img)
{
    if (img->fs && img->fd >= 0)
        img->fs->close(img->fd);
    img->fd = -1;
    img->sectors = 0;
}

int image_read(Image *img, uint32_t lba, void *data, int bytes)
{
    int64_t pos = (int64_t)lba * SECTOR;
    char *out = data;
    int count = img->parts ? img->parts : 1;

    while (bytes > 0) {
        int i = 0, n, attempt, ret;
        while (i < count && pos >= img->start[i + 1])
            i++;
        if (i == count)
            return -1;
        n = img->start[i + 1] - pos < bytes ? (int)(img->start[i + 1] - pos) : bytes;
        for (attempt = 0; ; attempt++) {
            ret = select_part(img, i) == 0
                    ? img->fs->read_at(img->fd, pos - img->start[i], out, n) : img->fd;
            if (ret == 0)
                break;
            if (attempt == 5) {
                img->fail_lba = (uint32_t)(pos / SECTOR);
                img->fail_code = ret;
                return -1;
            }
            /* e.g. after sleep mode: wait briefly, reopen the file */
            if (img->fd >= 0)
                img->fs->close(img->fd);
            img->fd = -1;
            img->fs->wait();
        }
        pos += n;
        out += n;
        bytes -= n;
    }
    return 0;
}

int image_open(Image *img, const ImageFs *fs, const char *path)
{
    size_t len = strlen(path);
    int i, max;

    memset(img, 0, sizeof(*img));
    img->fs = fs;
    img->fd = -1;
    if (len >= sizeof(img->path))
        return IMAGE_ERR_OPEN;
    memcpy(img->path, path, len + 1);
    if (len > 4 && !strcmp(path + len - 4, ".001"))
        img->parts = 1;
    max = img->parts ? IMAGE_MAX_PARTS : 1;

    for (i = 0; i < max; i++) {
        int64_t size;
        if (img->parts)
            img->parts = i + 1;
        if (select_part(img, i) < 0)
            break;
        size = fs->size(img->fd);
        /* all parts before the last one must consist of whole sectors */
        if (size <= 0 || (i && img->start[i] % SECTOR)) {
            image_close(img);
            return IMAGE_ERR_SIZE;
        }
        img->start[i + 1] = img->start[i] + size;
    }
    if (!i) {
        image_close(img);
        return IMAGE_ERR_OPEN;
    }
    if (img->parts)
        img->parts = i;
    img->sectors = (uint32_t)(img->start[i] / SECTOR);
    if (img->sectors < 17) {                /* smaller than any ISO image */
        image_close(img);
        return IMAGE_ERR_SIZE;
    }

    /* Is a part missing? The ISO9660 descriptor states the expected size. */
    if (img->parts) {
        /* static: the kernel stack of a syscall is small */
        static unsigned char pvd[SECTOR] __attribute__((aligned(64)));
        if (image_read(img, 16, pvd, SECTOR) == 0 && pvd[0] == 1
                && !memcmp(pvd + 1, "CD001", 5)) {
            uint32_t want = pvd[80] | (pvd[81] << 8) | (pvd[82] << 16)
                    | ((uint32_t)pvd[83] << 24);
            if (want > img->sectors) {
                image_close(img);
                return IMAGE_ERR_PARTS;
            }
        }
    }
    return 0;
}
