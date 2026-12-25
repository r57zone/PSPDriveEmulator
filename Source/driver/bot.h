/* Bulk-Only Transport: ein Befehl vom CBW bis zum CSW, ohne PSP-Abhaengigkeiten */
#ifndef BOT_H
#define BOT_H

#include <stdint.h>
#include "scsi.h"

#define BOT_CHUNK (64 * 1024)

typedef struct BotIo {
    /* Eine USB-Uebertragung zum PC. 0 = ok, -1 = abgebrochen */
    int (*send)(void *data, int size);
    /* Vom PC empfangen. Anzahl Bytes oder -1 */
    int (*recv)(void *data, int size);
    /* Bytes ab Sektor lba aus dem Image lesen. 0 = ok */
    int (*read)(uint32_t lba, void *data, int size);
    uint8_t *cbw;           /* 512 Bytes, auf 64 ausgerichtet */
    uint8_t *csw;           /* 64 Bytes */
    uint8_t *reply;         /* SCSI_REPLY_MAX Bytes */
    uint8_t *data;          /* BOT_CHUNK Bytes */
    uint64_t bytes_read;
    unsigned int read_errors;
} BotIo;

/* -1, wenn eine Uebertragung abgebrochen wurde */
int bot_command(BotIo *io, ScsiDrive *drive);

#endif
