/*
 * PSPDVD Kernel-Modul: meldet die PSP als USB-DVD-Laufwerk (Bulk-Only Transport).
 * Aufbau der USB-Deskriptoren nach usbhostfs aus PSPLINK (BSD-Lizenz,
 * (c) 2006 James F), siehe LICENSE-PSPLINK.txt.
 */
#include <pspkernel.h>
#include <pspsdk.h>
#include <pspsysmem_kernel.h>
#include <pspusb.h>
#include <pspusbbus.h>
#include <string.h>
#include "bot.h"
#include "image.h"
#include "../common/pspdvd.h"

PSP_MODULE_INFO("PSPDVD_Driver", PSP_MODULE_KERNEL, 1, 0);

#define DRIVER_NAME "PSPDVDDriver"
#define USB_PID     0x01CD

enum {
    EV_ATTACH = 1, EV_DETACH = 2, EV_RESET = 4, EV_STOP = 8,
    EV_IN_DONE = 16, EV_OUT_DONE = 32
};
#define EV_ABORT (EV_ATTACH | EV_DETACH | EV_RESET | EV_STOP)

/* --- Deskriptoren ---------------------------------------------------------- */

#define DEVDESC { 18, 1, 0x200, 0, 0, 0, 64, 0, 0, 0x100, 0, 0, 0, 1 }
#define CONFDESC { 9, 2, 9 + 9 + 2 * 7, 1, 1, 0, 0xC0, 0 }
/* Klasse 8 = Mass Storage, 6 = SCSI, 0x50 = Bulk-Only */
#define IFDESC { 9, 4, 0, 0, 2, 0x08, 0x06, 0x50, 0 }

static struct DeviceDescriptor devdesc_hi = DEVDESC, devdesc_full = DEVDESC;
static struct ConfigDescriptor confdesc_hi = CONFDESC, confdesc_full = CONFDESC;
static struct InterfaceDescriptor ifdesc_hi = IFDESC, ifdesc_full = IFDESC;
static struct EndpointDescriptor ep_hi[2] = {
    { 7, 5, 0x81, 2, 512, 0 }, { 7, 5, 0x02, 2, 512, 0 }
};
static struct EndpointDescriptor ep_full[2] = {
    { 7, 5, 0x81, 2, 64, 0 }, { 7, 5, 0x02, 2, 64, 0 }
};

static unsigned char strp[] = { 14, 3, 'P', 0, 'S', 0, 'P', 0, 'D', 0, 'V', 0, 'D', 0 };

static struct UsbEndpoint endp[3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 2, 0, 0 } };
static struct UsbInterface intf = { 0xFFFFFFFF, 0, 1 };
static struct UsbData usbdata[2] __attribute__((aligned(64)));

/* --- Zustand --------------------------------------------------------------- */

static unsigned char cbw_buf[512]          __attribute__((aligned(64)));
static unsigned char csw_buf[64]           __attribute__((aligned(64)));
static unsigned char reply[SCSI_REPLY_MAX] __attribute__((aligned(64)));
static unsigned char data_buf[BOT_CHUNK]   __attribute__((aligned(64)));
static unsigned char ep0_buf[64]           __attribute__((aligned(64)));

static struct UsbdDeviceReq req_in, req_out, req_ep0;
static SceUID g_event = -1, g_thread = -1;
static Image g_image = { .fd = -1 };
static ScsiDrive g_drive;
static volatile int g_connected;
static unsigned int g_errors;
static int g_active;

/* --- USB-Uebertragungen ---------------------------------------------------- */

static int in_done(struct UsbdDeviceReq *r, int a, int b)
{
    sceKernelSetEventFlag(g_event, EV_IN_DONE);
    return 0;
}

static int out_done(struct UsbdDeviceReq *r, int a, int b)
{
    sceKernelSetEventFlag(g_event, EV_OUT_DONE);
    return 0;
}

/* Wartet auf das Ende einer Anforderung. -1 bei Abbruch oder Fehler. */
static int wait_req(struct UsbdDeviceReq *r, struct UsbEndpoint *ep, u32 done)
{
    u32 bits = 0;

    if (sceKernelWaitEventFlag(g_event, done | EV_ABORT, PSP_EVENT_WAITOR, &bits, NULL) < 0)
        return -1;
    if (bits & EV_ABORT) {
        /* auf den Rueckruf warten, bevor die Anforderung neu benutzt wird */
        SceUInt timeout = 100000;
        sceUsbbdReqCancelAll(ep);
        sceKernelWaitEventFlag(g_event, done, PSP_EVENT_WAITOR, &bits, &timeout);
        return -1;
    }
    if (r->retcode != 0) {
        g_errors++;
        return -1;
    }
    return r->recvsize;
}

static int usb_send(void *data, int size)
{
    sceKernelDcacheWritebackRange(data, size);
    memset(&req_in, 0, sizeof(req_in));
    req_in.endp = &endp[1];
    req_in.data = data;
    req_in.size = size;
    req_in.func = in_done;
    sceKernelClearEventFlag(g_event, ~EV_IN_DONE);
    if (sceUsbbdReqSend(&req_in) < 0)
        return -1;
    return wait_req(&req_in, &endp[1], EV_IN_DONE) == size ? 0 : -1;
}

/* data muss auf 64 Byte ausgerichtet sein */
static int usb_recv(void *data, int size)
{
    int n;

    sceKernelDcacheWritebackInvalidateRange(data, (size + 63) & ~63);
    memset(&req_out, 0, sizeof(req_out));
    req_out.endp = &endp[2];
    req_out.data = data;
    req_out.size = size;
    req_out.func = out_done;
    sceKernelClearEventFlag(g_event, ~EV_OUT_DONE);
    if (sceUsbbdReqRecv(&req_out) < 0)
        return -1;
    n = wait_req(&req_out, &endp[2], EV_OUT_DONE);
    sceKernelDcacheInvalidateRange(data, (size + 63) & ~63);
    return n;
}

/* --- Image ----------------------------------------------------------------- */

static int fs_open(const char *path)
{
    return sceIoOpen(path, PSP_O_RDONLY, 0777);
}

static void fs_close(int fd)
{
    sceIoClose(fd);
}

static int64_t fs_size(int fd)
{
    return sceIoLseek(fd, 0, PSP_SEEK_END);
}

static int fs_read_at(int fd, int64_t pos, void *data, int size)
{
    SceOff at = sceIoLseek(fd, pos, PSP_SEEK_SET);
    int got;

    if (at != pos)
        return at < 0 ? (int)at : -1;
    got = sceIoRead(fd, data, size);
    return got == size ? 0 : got < 0 ? got : -2;    /* -2: Datei zu kurz */
}

static void fs_wait(void)
{
    sceKernelDelayThread(200000);
}

static const ImageFs g_fs = { fs_open, fs_close, fs_size, fs_read_at, fs_wait };

static int read_sectors(uint32_t lba, void *data, int bytes)
{
    return image_read(&g_image, lba, data, bytes);
}

static BotIo g_bot = {
    usb_send, usb_recv, read_sectors, cbw_buf, csw_buf, reply, data_buf, 0, 0
};

static int usb_thread(SceSize args, void *argp)
{
    u32 bits;

    for (;;) {
        sceKernelWaitEventFlag(g_event, EV_ATTACH | EV_STOP, PSP_EVENT_WAITOR, &bits, NULL);
        if (bits & EV_STOP)
            break;
        sceKernelClearEventFlag(g_event, ~(EV_ATTACH | EV_DETACH | EV_RESET));
        g_connected = 1;

        for (;;) {
            int res = bot_command(&g_bot, &g_drive);
            bits = 0;
            sceKernelPollEventFlag(g_event, EV_ABORT, PSP_EVENT_WAITOR, &bits);
            if (bits & (EV_STOP | EV_DETACH | EV_ATTACH))
                break;
            if (bits & EV_RESET)
                sceKernelClearEventFlag(g_event, ~EV_RESET);
            else if (res < 0)
                sceKernelDelayThread(10000);
        }
        g_connected = 0;
        if (bits & EV_STOP)
            break;
    }
    return 0;
}

/* --- Rueckrufe des Bustreibers --------------------------------------------- */

static int ep0_done(struct UsbdDeviceReq *r, int a, int b)
{
    return 0;
}

static int usb_recvctl(int arg1, int arg2, struct DeviceRequest *req)
{
    if (arg2 < 0)
        return -1;
    if (req->bmRequestType == 0xA1 && req->bRequest == 0xFE) {     /* Get Max LUN */
        ep0_buf[0] = 0;
        sceKernelDcacheWritebackRange(ep0_buf, 1);
        memset(&req_ep0, 0, sizeof(req_ep0));
        req_ep0.endp = &endp[0];
        req_ep0.data = ep0_buf;
        req_ep0.size = 1;
        req_ep0.unkc = 1;
        req_ep0.func = ep0_done;
        sceUsbbdReqSend(&req_ep0);
        return 0;
    }
    if (req->bmRequestType == 0x21 && req->bRequest == 0xFF) {     /* Bulk-Only Reset */
        sceKernelSetEventFlag(g_event, EV_RESET);
        return 0;
    }
    return -1;
}

static int usb_func28(int a, int b, int c) { return 0; }

static int usb_attach(int speed, void *a, void *b)
{
    sceKernelSetEventFlag(g_event, EV_ATTACH);
    return 0;
}

static int usb_detach(int a, int b, int c)
{
    sceKernelClearEventFlag(g_event, ~EV_ATTACH);
    sceKernelSetEventFlag(g_event, EV_DETACH);
    return 0;
}

static struct UsbDriver g_driver;

static void fill_usbdata(struct UsbData *u, const struct DeviceDescriptor *dev,
        const struct ConfigDescriptor *conf, const struct InterfaceDescriptor *ifd,
        const struct EndpointDescriptor *eps)
{
    int i;

    memcpy(u->devdesc, dev, sizeof(*dev));
    u->config.pconfdesc = &u->confdesc;
    u->config.pinterfaces = &u->interfaces;
    u->config.pinterdesc = &u->interdesc;
    u->config.pendp = u->endp;
    memcpy(u->confdesc.desc, conf, sizeof(*conf));
    u->confdesc.pinterfaces = &u->interfaces;
    u->interfaces.pinterdesc[0] = &u->interdesc;
    u->interfaces.intcount = 1;
    memcpy(u->interdesc.desc, ifd, sizeof(*ifd));
    u->interdesc.pendp = u->endp;
    for (i = 0; i < 2; i++)
        memcpy(u->endp[i].desc, &eps[i], sizeof(eps[i]));
}

static void destroy_thread(void)
{
    if (g_thread >= 0) {
        SceUInt timeout = 1000000;
        sceKernelSetEventFlag(g_event, EV_STOP);
        sceKernelWaitThreadEnd(g_thread, &timeout);
        sceKernelTerminateDeleteThread(g_thread);
        g_thread = -1;
    }
    if (g_event >= 0) {
        sceKernelDeleteEventFlag(g_event);
        g_event = -1;
    }
}

static int usb_start(int size, void *args)
{
    memset(usbdata, 0, sizeof(usbdata));
    fill_usbdata(&usbdata[0], &devdesc_hi, &confdesc_hi, &ifdesc_hi, ep_hi);
    fill_usbdata(&usbdata[1], &devdesc_full, &confdesc_full, &ifdesc_full, ep_full);
    g_driver.devp_hi = usbdata[0].devdesc;
    g_driver.confp_hi = &usbdata[0].config;
    g_driver.devp = usbdata[1].devdesc;
    g_driver.confp = &usbdata[1].config;

    g_event = sceKernelCreateEventFlag("PSPDVDEvent", 0x200, 0, NULL);
    if (g_event < 0)
        return -1;
    g_thread = sceKernelCreateThread("PSPDVDThread", usb_thread, 16, 0x4000, 0, NULL);
    if (g_thread < 0 || sceKernelStartThread(g_thread, 0, NULL) < 0) {
        destroy_thread();
        return -1;
    }
    return 0;
}

static int usb_stop(int size, void *args)
{
    destroy_thread();
    return 0;
}

static struct UsbDriver g_driver = {
    DRIVER_NAME, 3, endp, &intf,
    NULL, NULL, NULL, NULL,
    (struct StringDescriptor *)strp,
    usb_recvctl, usb_func28, usb_attach, usb_detach,
    0, usb_start, usb_stop, NULL
};

/* --- Exporte fuer die Oberflaeche ------------------------------------------ */

static void stop_drive(void)
{
    if (g_active) {
        sceUsbDeactivate(USB_PID);
        sceUsbStop(DRIVER_NAME, 0, NULL);
        sceUsbStop(PSP_USBBUS_DRIVERNAME, 0, NULL);
        g_active = 0;
    }
    image_close(&g_image);
    g_connected = 0;
}

static int start_drive(const char *path)
{
    int ret;

    if (!path || ((u32)path & 0x80000000) || strlen(path) >= IMAGE_PATH_MAX)
        return -1;
    stop_drive();

    ret = image_open(&g_image, &g_fs, path);
    if (ret < 0)
        return ret;
    scsi_init(&g_drive, g_image.sectors);
    g_bot.bytes_read = 0;
    g_bot.read_errors = 0;
    g_errors = 0;

    ret = sceUsbStart(PSP_USBBUS_DRIVERNAME, 0, NULL);
    if (ret < 0 && ret != (int)PSP_USB_ERROR_ALREADY_DONE)
        goto fail;
    ret = sceUsbStart(DRIVER_NAME, 0, NULL);
    if (ret < 0)
        goto fail_bus;
    ret = sceUsbActivate(USB_PID);
    if (ret < 0) {
        sceUsbStop(DRIVER_NAME, 0, NULL);
        goto fail_bus;
    }
    g_active = 1;
    return 0;

fail_bus:
    sceUsbStop(PSP_USBBUS_DRIVERNAME, 0, NULL);
fail:
    stop_drive();
    return ret;
}

int dvdStart(const char *path)
{
    u32 k1 = pspSdkSetK1(0);
    int ret = start_drive(path);
    pspSdkSetK1(k1);
    return ret;
}

int dvdStop(void)
{
    u32 k1 = pspSdkSetK1(0);
    stop_drive();
    pspSdkSetK1(k1);
    return 0;
}

int dvdGetStatus(DvdStatus *status)
{
    u32 k1;

    /* Zeiger aus dem User-Modus darf nicht in den Kernel zeigen */
    if (!status || ((u32)status & 0x80000000))
        return -1;
    k1 = pspSdkSetK1(0);
    status->connected = g_connected;
    status->ejected = !g_drive.present;
    status->kb_read = (unsigned int)(g_bot.bytes_read >> 10);
    status->errors = g_bot.read_errors;
    status->usb_retries = g_errors;
    status->fail_sector = g_image.fail_lba;
    status->fail_code = g_image.fail_code;
    pspSdkSetK1(k1);
    return 0;
}

int module_start(SceSize args, void *argp)
{
    int ret = sceUsbbdRegister(&g_driver);
    return ret < 0 ? 1 : 0;                 /* 1 = nicht resident bleiben */
}

int module_stop(SceSize args, void *argp)
{
    stop_drive();
    sceUsbbdUnregister(&g_driver);
    return 0;
}
