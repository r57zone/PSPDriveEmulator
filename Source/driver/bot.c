#include <string.h>
#include "bot.h"

static uint32_t le32(const uint8_t *p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

/*
 * Wichtig: Ein Paket, das kuerzer als 512 Bytes ist, beendet fuer den PC die
 * Datenphase. Jede Uebertragung vor der letzten muss deshalb BOT_CHUNK bzw.
 * ein Vielfaches von 512 lang sein.
 */
static int data_in(BotIo *io, ScsiDrive *drive, const ScsiResult *r,
        uint32_t expected, uint32_t *useful, int *status)
{
    uint32_t sent = 0;

    if (r->count) {
        uint32_t lba = r->lba, left = r->count;
        while (left && sent < expected) {
            uint32_t max = BOT_CHUNK / SCSI_SECTOR_SIZE;
            uint32_t sectors = left > max ? max : left;
            uint32_t bytes = sectors * SCSI_SECTOR_SIZE;
            uint32_t n = bytes > expected - sent ? expected - sent : bytes;
            if (io->read(lba, io->data, bytes) < 0) {
                scsi_set_sense(drive, 3, 0x11, 0);      /* Lesefehler */
                *status = 1;
                io->read_errors++;
                break;
            }
            if (io->send(io->data, n) < 0)
                return -1;
            sent += n;
            *useful += n;
            io->bytes_read += n;
            lba += sectors;
            left -= sectors;
        }
        if (*status == 0 && (uint64_t)r->count * SCSI_SECTOR_SIZE > expected)
            *status = 2;                                /* Phasenfehler */
    }

    /* Kurze Antworten und Fehlerfaelle: in einem Stueck mit Nullen auffuellen */
    while (sent < expected) {
        uint32_t n = expected - sent > BOT_CHUNK ? BOT_CHUNK : expected - sent;
        memset(io->data, 0, n);
        if (!sent && !r->count && r->length) {
            uint32_t have = r->length < n ? r->length : n;
            memcpy(io->data, io->reply, have);
            *useful = have;
        }
        if (io->send(io->data, n) < 0)
            return -1;
        sent += n;
    }
    return 0;
}

int bot_command(BotIo *io, ScsiDrive *drive)
{
    ScsiResult r;
    uint32_t tag, expected, useful = 0;
    int status, n;
    uint8_t cdb[16], dir_in;

    n = io->recv(io->cbw, 512);
    if (n < 0)
        return -1;
    if (n != 31 || le32(io->cbw) != 0x43425355)
        return 0;                                   /* kein gueltiger CBW */

    tag = le32(io->cbw + 4);
    expected = le32(io->cbw + 8);
    dir_in = io->cbw[12] & 0x80;
    memcpy(cdb, io->cbw + 15, 16);

    scsi_execute(drive, cdb, io->cbw[13] & 0x0F, io->reply, &r);
    status = r.ok ? 0 : 1;

    if (dir_in) {
        if (data_in(io, drive, &r, expected, &useful, &status) < 0)
            return -1;
    } else {
        /* Daten vom PC werden nicht gebraucht, aber abgeholt */
        uint32_t left = expected;
        while (left) {
            n = io->recv(io->data, left > BOT_CHUNK ? BOT_CHUNK : left);
            if (n <= 0)
                return -1;
            left -= (uint32_t)n > left ? left : (uint32_t)n;
        }
        useful = expected;
        if (r.count || (r.length && !expected))
            status = 2;
    }

    put_le32(io->csw, 0x53425355);
    put_le32(io->csw + 4, tag);
    put_le32(io->csw + 8, expected - useful);
    io->csw[12] = status;
    return io->send(io->csw, 13);
}
