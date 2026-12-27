/* SCSI/MMC command set of a DVD-ROM drive, no PSP dependencies */
#ifndef SCSI_H
#define SCSI_H

#include <stdint.h>

#define SCSI_SECTOR_SIZE 2048
#define SCSI_REPLY_MAX   4096   /* minimum size of the reply buffer */

typedef struct ScsiDrive {
    uint32_t sectors;
    int present;            /* medium inserted */
    int prevent;            /* ejecting locked */
    int event;              /* 0 = none, 2 = new medium, 3 = removed */
    uint8_t key, asc, ascq; /* sense data */
} ScsiDrive;

typedef struct ScsiResult {
    int ok;
    uint32_t length;        /* bytes in the reply buffer */
    uint32_t lba, count;    /* count > 0: send sectors from the image */
} ScsiResult;

void scsi_init(ScsiDrive *d, uint32_t sectors);
void scsi_set_sense(ScsiDrive *d, uint8_t key, uint8_t asc, uint8_t ascq);
void scsi_execute(ScsiDrive *d, const uint8_t cdb[16], int lun, uint8_t *reply, ScsiResult *r);

#endif
