/* Test des SCSI-Befehlssatzes auf dem PC: make test */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../driver/scsi.h"

static ScsiDrive d;
static ScsiResult r;
static uint8_t *b;

#include <stdarg.h>
static void cmd(int n, ...)
{
    uint8_t cdb[16] = { 0 };
    va_list ap;
    int i;
    va_start(ap, n);
    for (i = 0; i < n; i++)
        cdb[i] = va_arg(ap, int);
    va_end(ap);
    scsi_execute(&d, cdb, 0, b, &r);
    assert(r.length <= SCSI_REPLY_MAX);
}

static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3];
}

int main(void)
{
    int i, j;

    b = malloc(SCSI_REPLY_MAX);
    scsi_init(&d, 1000000);

    cmd(5, 0x12, 0, 0, 0, 36);
    assert(r.ok && r.length == 36 && b[0] == 0x05 && b[1] == 0x80);
    cmd(5, 0x12, 0, 0, 0, 5);
    assert(r.length == 5);

    cmd(1, 0x25);
    assert(r.length == 8 && be32(b) == 999999 && be32(b + 4) == 2048);

    cmd(10, 0x28, 0, 0, 0, 0, 16, 0, 0, 32, 0);
    assert(r.ok && r.lba == 16 && r.count == 32);
    cmd(10, 0x28, 0, 0x00, 0x0F, 0x42, 0x3F, 0, 0, 1, 0);        /* letzter Sektor */
    assert(r.ok && r.count == 1);
    cmd(10, 0x28, 0, 0x00, 0x0F, 0x42, 0x40, 0, 0, 1, 0);        /* dahinter */
    assert(!r.ok && r.count == 0 && d.key == 5 && d.asc == 0x21);
    cmd(12, 0xA8, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF);  /* Ueberlauf */
    assert(!r.ok);
    cmd(5, 0x03, 0, 0, 0, 18);
    assert(r.length == 18 && b[2] == 5 && b[12] == 0x21 && d.key == 0);

    cmd(10, 0x43, 0, 0, 0, 0, 0, 0, 0x03, 0x24, 0);              /* TOC */
    assert(r.length == 20 && b[1] == 18 && b[14] == 0xAA && be32(b + 16) == 1000000);
    cmd(10, 0x43, 2, 0, 0, 0, 0, 0xAA, 0, 12, 0);                /* MSF, Lead-out */
    assert(r.length == 12 && b[9] == (1000150 / 4500) && b[11] == 1000150 % 75);
    cmd(10, 0x43, 2, 2, 0, 0, 0, 1, 0x10, 0, 0);                 /* Full TOC */
    assert(r.length == 48 && b[4 + 3] == 0xA0 && b[37 + 3] == 0x01);

    cmd(10, 0x46, 0, 0, 0, 0, 0, 0, 0x10, 0, 0);                 /* Konfiguration */
    assert(r.ok && be32(b) == r.length - 4 && b[7] == 0x10);
    cmd(10, 0x46, 2, 0, 0x10, 0, 0, 0, 0x10, 0, 0);
    assert(r.length == 20 && b[9] == 0x10);

    cmd(10, 0x4A, 1, 0, 0, 0x10, 0, 0, 0, 8, 0);
    assert(b[4] == 2 && b[5] == 2);
    cmd(10, 0x4A, 1, 0, 0, 0x10, 0, 0, 0, 8, 0);
    assert(b[4] == 0);

    cmd(12, 0xAD, 0, 0, 0, 0, 0, 0, 0, 0x08, 0x04, 0, 0);
    assert(r.length == 2052 && be32(b + 12) == 0x30000 + 999999);

    cmd(10, 0x5A, 0, 0x2A, 0, 0, 0, 0, 0, 0xFF, 0);
    assert(r.length == 28 && b[1] == 26 && b[8] == 0x2A);
    cmd(6, 0x1A, 0, 0x3F, 0, 0xFF, 0);
    assert(r.length == 32 && b[0] == 31);

    cmd(5, 0x1E, 0, 0, 0, 1);                                    /* Sperren */
    cmd(5, 0x1B, 0, 0, 0, 2);
    assert(!r.ok && d.present && d.asc == 0x53);
    cmd(5, 0x1E, 0, 0, 0, 0);
    cmd(5, 0x1B, 0, 0, 0, 2);                                    /* Auswerfen */
    assert(r.ok && !d.present);
    cmd(1, 0x00);
    assert(!r.ok && d.key == 2 && d.asc == 0x3A);
    cmd(10, 0x28, 0, 0, 0, 0, 0, 0, 0, 1, 0);
    assert(!r.ok && r.count == 0);
    cmd(5, 0x1B, 0, 0, 0, 3);                                    /* Einlegen */
    cmd(1, 0x00);
    assert(r.ok);

    cmd(1, 0xFF);
    assert(!r.ok && d.asc == 0x20);

    /* Zufaellige Befehle: keine Speicherfehler */
    srand(1);
    for (i = 0; i < 2000000; i++) {
        uint8_t cdb[16];
        for (j = 0; j < 16; j++)
            cdb[j] = rand();
        scsi_execute(&d, cdb, rand() % 8 ? 0 : 1, b, &r);
        assert(r.length <= SCSI_REPLY_MAX);
        assert(!r.count || (r.lba <= d.sectors && r.count <= d.sectors - r.lba));
    }
    free(b);
    puts("Alle Tests bestanden.");
    return 0;
}
