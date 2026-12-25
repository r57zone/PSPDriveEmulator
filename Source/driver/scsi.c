#include <string.h>
#include "scsi.h"

static uint32_t be16(const uint8_t *p) { return (p[0] << 8) | p[1]; }
static uint32_t be32(const uint8_t *p) { return ((uint32_t)be16(p) << 16) | be16(p + 2); }
static void put16(uint8_t *p, uint32_t v) { p[0] = v >> 8; p[1] = v; }
static void put32(uint8_t *p, uint32_t v) { put16(p, v >> 16); put16(p + 2, v); }

void scsi_set_sense(ScsiDrive *d, uint8_t key, uint8_t asc, uint8_t ascq)
{
    d->key = key;
    d->asc = asc;
    d->ascq = ascq;
}

void scsi_init(ScsiDrive *d, uint32_t sectors)
{
    memset(d, 0, sizeof(*d));
    d->sectors = sectors;
    d->present = 1;
    d->event = 2;
}

static void fail(ScsiDrive *d, ScsiResult *r, uint8_t key, uint8_t asc, uint8_t ascq)
{
    scsi_set_sense(d, key, asc, ascq);
    r->ok = 0;
    r->length = 0;
    r->count = 0;
}

static void reply_len(ScsiResult *r, uint32_t len, uint32_t alloc)
{
    r->length = len < alloc ? len : alloc;
}

/* Adresse als LBA oder als Minute/Sekunde/Frame */
static void put_addr(uint8_t *p, uint32_t lba, int msf)
{
    if (msf) {
        uint32_t f = lba + 150;
        uint32_t m = f / (75 * 60);
        p[0] = 0;
        p[1] = m > 255 ? 255 : m;
        p[2] = (f / 75) % 60;
        p[3] = f % 75;
    } else {
        put32(p, lba);
    }
}

static void do_inquiry(ScsiDrive *d, const uint8_t *cdb, int lun, uint8_t *b, ScsiResult *r)
{
    uint32_t alloc = be16(cdb + 3);

    if (cdb[1] & 1) {                       /* Vital Product Data */
        b[0] = 0x05;
        b[1] = cdb[2];
        if (cdb[2] == 0x00) {
            b[3] = 2;
            b[4] = 0x00;
            b[5] = 0x80;
            reply_len(r, 6, alloc);
        } else if (cdb[2] == 0x80) {
            b[3] = 8;
            memcpy(b + 4, "PSPDVD01", 8);
            reply_len(r, 12, alloc);
        } else {
            fail(d, r, 5, 0x24, 0);
        }
        return;
    }

    b[0] = lun ? 0x7F : 0x05;               /* CD/DVD-Laufwerk */
    b[1] = 0x80;                            /* Wechselmedium */
    b[2] = 0x05;
    b[3] = 0x02;
    b[4] = 31;
    memcpy(b + 8, "PSP     ", 8);
    memcpy(b + 16, "Virtual DVD-ROM ", 16);
    memcpy(b + 32, "0.1 ", 4);
    reply_len(r, 36, alloc);
}

static uint32_t mode_pages(uint8_t page, uint8_t *p)
{
    uint32_t n = 0;

    if (page == 0x01 || page == 0x3F) {     /* Fehlerbehandlung */
        p[n] = 0x01;
        p[n + 1] = 0x06;
        p[n + 3] = 3;
        n += 8;
    }
    if (page == 0x2A || page == 0x3F) {     /* Faehigkeiten */
        uint8_t *q = p + n;
        q[0] = 0x2A;
        q[1] = 0x12;
        q[2] = 0x0B;                        /* liest CD-R, CD-RW, DVD-ROM */
        q[4] = 0x70;
        q[6] = 0x29;                        /* Schublade, sperrbar, auswerfbar */
        put16(q + 8, 5540);                 /* maximale Lesegeschwindigkeit */
        put16(q + 12, 512);
        put16(q + 14, 5540);
        n += 20;
    }
    return n;
}

static void do_mode_sense(ScsiDrive *d, const uint8_t *cdb, uint8_t *b, ScsiResult *r)
{
    int ten = cdb[0] == 0x5A;
    uint32_t header = ten ? 8 : 4;
    uint32_t n = mode_pages(cdb[2] & 0x3F, b + header);

    if (!n) {
        fail(d, r, 5, 0x24, 0);
        return;
    }
    if (ten) {
        put16(b, header + n - 2);
        reply_len(r, header + n, be16(cdb + 7));
    } else {
        b[0] = header + n - 1;
        reply_len(r, header + n, cdb[4]);
    }
}

static void do_read_toc(ScsiDrive *d, const uint8_t *cdb, uint8_t *b, ScsiResult *r)
{
    int msf = cdb[1] & 2;
    int format = cdb[2] & 0x0F;
    int track = cdb[6];
    uint32_t alloc = be16(cdb + 7);
    uint32_t n = 4;

    if (!format)
        format = cdb[9] >> 6;               /* aeltere Schreibweise */

    b[2] = 1;
    b[3] = 1;
    if (format == 0) {
        if (track > 1 && track != 0xAA) {
            fail(d, r, 5, 0x24, 0);
            return;
        }
        if (track <= 1) {
            b[n + 1] = 0x14;
            b[n + 2] = 1;
            put_addr(b + n + 4, 0, msf);
            n += 8;
        }
        b[n + 1] = 0x14;
        b[n + 2] = 0xAA;
        put_addr(b + n + 4, d->sectors, msf);
        n += 8;
    } else if (format == 1) {
        b[n + 1] = 0x14;
        b[n + 2] = 1;
        put_addr(b + n + 4, 0, msf);
        n += 8;
    } else if (format == 2) {               /* Full TOC, immer in MSF */
        static const uint8_t points[4] = { 0xA0, 0xA1, 0xA2, 0x01 };
        uint8_t addr[4];
        int i;
        for (i = 0; i < 4; i++, n += 11) {
            uint8_t *e = b + n;
            e[0] = 1;                       /* Session */
            e[1] = 0x14;
            e[3] = points[i];
            if (i < 2) {
                e[8] = 1;                   /* erster bzw. letzter Track */
            } else {
                put_addr(addr, i == 2 ? d->sectors : 0, 1);
                memcpy(e + 8, addr + 1, 3);
            }
        }
    } else {
        fail(d, r, 5, 0x24, 0);
        return;
    }
    put16(b, n - 2);
    reply_len(r, n, alloc);
}

/* Ein Feature-Deskriptor fuer GET CONFIGURATION */
typedef struct Feature {
    uint16_t code;
    uint8_t flags, len;
    uint8_t data[8];
} Feature;

static const Feature features[] = {
    { 0x0000, 0x03, 8, { 0x00, 0x10, 0x01, 0x00, 0x00, 0x08, 0x00, 0x00 } }, /* Profile: DVD-ROM aktiv */
    { 0x0001, 0x0B, 8, { 0x00, 0x00, 0x00, 0x08, 0x01, 0x00, 0x00, 0x00 } }, /* Core, USB */
    { 0x0002, 0x07, 4, { 0x02 } },                                           /* Morphing */
    { 0x0003, 0x03, 4, { 0x29 } },                                           /* Wechselmedium */
    { 0x0010, 0x01, 8, { 0x00, 0x00, 0x08, 0x00, 0x00, 0x10, 0x01, 0x00 } }, /* Random Readable */
    { 0x001F, 0x09, 4, { 0x00 } },                                           /* DVD Read */
};

static void do_get_configuration(ScsiDrive *d, const uint8_t *cdb, uint8_t *b, ScsiResult *r)
{
    int rt = cdb[1] & 3;
    uint32_t start = be16(cdb + 2);
    uint32_t n = 8;
    unsigned i;

    for (i = 0; i < sizeof(features) / sizeof(features[0]); i++) {
        const Feature *f = &features[i];
        if (rt == 2 ? f->code != start : f->code < start)
            continue;
        put16(b + n, f->code);
        b[n + 2] = f->flags;
        b[n + 3] = f->len;
        memcpy(b + n + 4, f->data, f->len);
        if (f->code == 0 && !d->present)
            b[n + 6] = 0;                    /* kein Profil aktiv */
        n += 4 + f->len;
    }
    put32(b, n - 4);
    put16(b + 6, d->present ? 0x0010 : 0);
    reply_len(r, n, be16(cdb + 7));
}

static void do_event_status(ScsiDrive *d, const uint8_t *cdb, uint8_t *b, ScsiResult *r)
{
    if (!(cdb[1] & 1)) {                    /* nur Abfragebetrieb */
        fail(d, r, 5, 0x24, 0);
        return;
    }
    b[3] = 0x10;                            /* unterstuetzt: Media */
    if (cdb[4] & 0x10) {
        uint32_t alloc = be16(cdb + 7);
        put16(b, 6);
        b[2] = 0x04;
        b[4] = d->event;
        b[5] = d->present ? 0x02 : 0;
        reply_len(r, 8, alloc);
        if (alloc >= 8)
            d->event = 0;
    } else {
        put16(b, 2);
        b[2] = 0x80;
        reply_len(r, 4, be16(cdb + 7));
    }
}

static void do_dvd_structure(ScsiDrive *d, const uint8_t *cdb, uint8_t *b, ScsiResult *r)
{
    uint32_t alloc = be16(cdb + 8);

    switch (cdb[7]) {
    case 0x00:                              /* physikalisches Format */
        put16(b, 2050);
        b[4] = 0x01;
        b[5] = 0x0F;
        b[6] = 0x01;
        put32(b + 8, 0x30000);
        put32(b + 12, 0x30000 + d->sectors - 1);
        reply_len(r, 2052, alloc);
        break;
    case 0x01:                              /* Kopierschutz: keiner */
        put16(b, 6);
        reply_len(r, 8, alloc);
        break;
    case 0x04:                              /* Herstellerdaten: leer */
        put16(b, 2050);
        reply_len(r, 2052, alloc);
        break;
    default:
        fail(d, r, 5, 0x24, 0);
    }
}

static void do_read(ScsiDrive *d, uint32_t lba, uint32_t count, ScsiResult *r)
{
    if (lba > d->sectors || count > d->sectors - lba) {
        fail(d, r, 5, 0x21, 0);
        return;
    }
    r->lba = lba;
    r->count = count;
}

static int needs_medium(uint8_t op)
{
    switch (op) {
    case 0x00: case 0x25: case 0x28: case 0x2B: case 0x2F: case 0x43:
    case 0x51: case 0x52: case 0xA8: case 0xAD: case 0xBE:
        return 1;
    }
    return 0;
}

void scsi_execute(ScsiDrive *d, const uint8_t cdb[16], int lun, uint8_t *b, ScsiResult *r)
{
    uint8_t op = cdb[0];

    memset(b, 0, SCSI_REPLY_MAX);
    memset(r, 0, sizeof(*r));
    r->ok = 1;

    if (lun && op != 0x12 && op != 0x03) {
        fail(d, r, 5, 0x25, 0);
        return;
    }
    if (op != 0x03)
        scsi_set_sense(d, 0, 0, 0);
    if (!d->present && needs_medium(op)) {
        fail(d, r, 2, 0x3A, 0);
        return;
    }

    switch (op) {
    case 0x00:                              /* TEST UNIT READY */
    case 0x2B:                              /* SEEK(10) */
    case 0x2F:                              /* VERIFY(10) */
    case 0x35:                              /* SYNCHRONIZE CACHE */
    case 0xBB:                              /* SET CD SPEED */
        break;
    case 0x03:                              /* REQUEST SENSE */
        b[0] = 0x70;
        b[2] = d->key;
        b[7] = 10;
        b[12] = d->asc;
        b[13] = d->ascq;
        reply_len(r, 18, cdb[4]);
        scsi_set_sense(d, 0, 0, 0);
        break;
    case 0x12:
        do_inquiry(d, cdb, lun, b, r);
        break;
    case 0x1A:
    case 0x5A:
        do_mode_sense(d, cdb, b, r);
        break;
    case 0x1B:                              /* START STOP UNIT */
        if ((cdb[4] & 0xF0) == 0 && (cdb[4] & 2)) {
            int load = cdb[4] & 1;
            if (!load && d->prevent) {
                fail(d, r, 5, 0x53, 2);
            } else if (d->present != load) {
                d->present = load;
                d->event = load ? 2 : 3;
            }
        }
        break;
    case 0x1E:                              /* PREVENT ALLOW MEDIUM REMOVAL */
        d->prevent = cdb[4] & 1;
        break;
    case 0x23:                              /* READ FORMAT CAPACITIES */
        b[3] = 8;
        put32(b + 4, d->sectors);
        put32(b + 8, SCSI_SECTOR_SIZE);
        b[8] = d->present ? 0x02 : 0x03;
        reply_len(r, 12, be16(cdb + 7));
        break;
    case 0x25:                              /* READ CAPACITY(10) */
        put32(b, d->sectors - 1);
        put32(b + 4, SCSI_SECTOR_SIZE);
        r->length = 8;
        break;
    case 0x28:
        do_read(d, be32(cdb + 2), be16(cdb + 7), r);
        break;
    case 0xA8:
        do_read(d, be32(cdb + 2), be32(cdb + 6), r);
        break;
    case 0x43:
        do_read_toc(d, cdb, b, r);
        break;
    case 0x46:
        do_get_configuration(d, cdb, b, r);
        break;
    case 0x4A:
        do_event_status(d, cdb, b, r);
        break;
    case 0x51:                              /* READ DISC INFORMATION */
        put16(b, 32);
        b[2] = 0x0E;
        b[3] = b[4] = b[5] = b[6] = 1;
        b[7] = 0x20;
        reply_len(r, 34, be16(cdb + 7));
        break;
    case 0x52:                              /* READ TRACK INFORMATION */
        put16(b, 34);
        b[2] = b[3] = 1;
        b[5] = 0x04;
        b[6] = 0x01;
        put32(b + 24, d->sectors);
        put32(b + 28, d->sectors - 1);
        reply_len(r, 36, be16(cdb + 7));
        break;
    case 0xAD:
        do_dvd_structure(d, cdb, b, r);
        break;
    case 0xBD:                              /* MECHANISM STATUS */
        reply_len(r, 8, be16(cdb + 8));
        break;
    case 0xBE:                              /* READ CD gilt nicht fuer DVD */
        fail(d, r, 5, 0x64, 0);
        break;
    default:
        fail(d, r, 5, 0x20, 0);
    }
}
