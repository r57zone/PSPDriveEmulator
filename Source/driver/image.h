/* Image aus einer Datei (x.iso) oder mehreren Teilen (x.iso.001, .002, ...) */
#ifndef IMAGE_H
#define IMAGE_H

#include <stdint.h>

#define IMAGE_MAX_PARTS 32
#define IMAGE_PATH_MAX  256

typedef struct ImageFs {
    int (*open)(const char *path);                  /* < 0: Fehler */
    void (*close)(int fd);
    int64_t (*size)(int fd);
    int (*read_at)(int fd, int64_t pos, void *data, int size); /* 0 = ok, < 0 */
    void (*wait)(void);                             /* Pause vor neuem Versuch */
} ImageFs;

typedef struct Image {
    const ImageFs *fs;
    char path[IMAGE_PATH_MAX];
    int parts;              /* 0 = ungeteilt */
    int current;            /* geoeffneter Teil (ab 0) */
    int fd;
    int64_t start[IMAGE_MAX_PARTS + 1];             /* Anfang jedes Teils */
    uint32_t sectors;
    uint32_t fail_lba;      /* Sektor des letzten Lesefehlers */
    int fail_code;          /* 0 = keiner */
} Image;

enum { IMAGE_ERR_OPEN = -1, IMAGE_ERR_SIZE = -2, IMAGE_ERR_PARTS = -3 };

int image_open(Image *img, const ImageFs *fs, const char *path);
void image_close(Image *img);
int image_read(Image *img, uint32_t lba, void *data, int bytes);    /* 0 = ok */

#endif
