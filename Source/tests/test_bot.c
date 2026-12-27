/* Test of the Bulk-Only Transport: simulates the PC including USB packet boundaries */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../driver/bot.h"

static uint8_t cbw[512], csw[64], reply[SCSI_REPLY_MAX], data[BOT_CHUNK];
static uint8_t pc_cbw[31], pc_data[1 << 20], pc_csw[13];
static uint32_t expected, got;
static int data_done, have_csw, fail_read;

static int pc_recv(void *p, int size)
{
    assert(size >= 31);
    memcpy(p, pc_cbw, 31);
    return 31;
}

/* Behaves like a host: a short packet ends the data phase */
static int pc_send(void *p, int size)
{
    if (!data_done && got < expected) {
        assert(got + size <= expected);
        memcpy(pc_data + got, p, size);
        got += size;
        if (got == expected || size % 512)
            data_done = 1;
    } else {
        assert(!have_csw && size == 13);
        memcpy(pc_csw, p, 13);
        have_csw = 1;
    }
    return 0;
}

static int img_read(uint32_t lba, void *p, int size)
{
    int i;
    if (fail_read)
        return -1;
    for (i = 0; i < size; i++)
        ((uint8_t *)p)[i] = (uint8_t)(lba + i / 2048);
    return 0;
}

static BotIo io = { pc_send, pc_recv, img_read, cbw, csw, reply, data, 0, 0 };
static ScsiDrive drive;

static void run(uint32_t len, const uint8_t *cdb, int status, uint32_t residue)
{
    memset(pc_cbw, 0, sizeof(pc_cbw));
    memcpy(pc_cbw, "USBC\1\2\3\4", 8);
    memcpy(pc_cbw + 8, &len, 4);            /* the test machine is little endian */
    pc_cbw[12] = 0x80;
    pc_cbw[14] = 10;
    memcpy(pc_cbw + 15, cdb, 16);
    expected = len;
    got = data_done = have_csw = 0;
    memset(pc_data, 0xEE, sizeof(pc_data));

    assert(bot_command(&io, &drive) == 0);
    assert(got == expected);                /* the PC gets exactly the amount of data */
    assert(have_csw && !memcmp(pc_csw, "USBS\1\2\3\4", 8));
    assert(!memcmp(pc_csw + 8, &residue, 4));
    assert(pc_csw[12] == status);
}

int main(void)
{
    static const uint8_t inquiry[16] = { 0x12, 0, 0, 0, 255 };
    static const uint8_t sense[16] = { 0x1A, 0, 0x3F, 0, 192 };
    static const uint8_t unknown[16] = { 0xF0 };
    static const uint8_t read100[16] = { 0x28, 0, 0, 0, 0, 7, 0, 0, 100, 0 };

    scsi_init(&drive, 1000);
    run(255, inquiry, 0, 255 - 36);
    assert(pc_data[0] == 0x05 && pc_data[36] == 0);
    run(36, inquiry, 0, 0);
    run(192, sense, 0, 192 - 32);
    run(0, (const uint8_t[16]){ 0 }, 0, 0);
    run(512, unknown, 1, 512);
    run(100 * 2048, read100, 0, 0);
    assert(pc_data[0] == 7 && pc_data[99 * 2048] == 106);
    run(4096, read100, 2, 0);
    fail_read = 1;
    run(100 * 2048, read100, 1, 100 * 2048);
    assert(drive.key == 3);
    puts("BOT tests passed.");
    return 0;
}
