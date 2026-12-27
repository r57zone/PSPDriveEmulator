/* Bulk-Only Transport: one command from CBW to CSW, no PSP dependencies */
#ifndef BOT_H
#define BOT_H

#include <stdint.h>
#include "scsi.h"

#define BOT_CHUNK (64 * 1024)

typedef struct BotIo {
    /* One USB transfer to the PC. 0 = ok, -1 = aborted */
    int (*send)(void *data, int size);
    /* Receive from the PC. Number of bytes or -1 */
    int (*recv)(void *data, int size);
    /* Read bytes from the image starting at sector lba. 0 = ok */
    int (*read)(uint32_t lba, void *data, int size);
    uint8_t *cbw;           /* 512 bytes, 64-byte aligned */
    uint8_t *csw;           /* 64 Bytes */
    uint8_t *reply;         /* SCSI_REPLY_MAX Bytes */
    uint8_t *data;          /* BOT_CHUNK Bytes */
    uint64_t bytes_read;
    unsigned int read_errors;
} BotIo;

/* -1 if a transfer was aborted */
int bot_command(BotIo *io, ScsiDrive *drive);

#endif
