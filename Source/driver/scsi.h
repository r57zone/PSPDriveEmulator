/* SCSI/MMC-Befehlssatz eines DVD-ROM-Laufwerks, ohne PSP-Abhaengigkeiten */
#ifndef SCSI_H
#define SCSI_H

#include <stdint.h>

#define SCSI_SECTOR_SIZE 2048
#define SCSI_REPLY_MAX   4096   /* Mindestgroesse des Antwortpuffers */

typedef struct ScsiDrive {
    uint32_t sectors;
    int present;            /* Medium eingelegt */
    int prevent;            /* Auswerfen gesperrt */
    int event;              /* 0 = keins, 2 = neues Medium, 3 = entfernt */
    uint8_t key, asc, ascq; /* Sense-Daten */
} ScsiDrive;

typedef struct ScsiResult {
    int ok;
    uint32_t length;        /* Bytes im Antwortpuffer */
    uint32_t lba, count;    /* count > 0: Sektoren aus dem Image senden */
} ScsiResult;

void scsi_init(ScsiDrive *d, uint32_t sectors);
void scsi_set_sense(ScsiDrive *d, uint8_t key, uint8_t asc, uint8_t ascq);
void scsi_execute(ScsiDrive *d, const uint8_t cdb[16], int lun, uint8_t *reply, ScsiResult *r);

#endif
