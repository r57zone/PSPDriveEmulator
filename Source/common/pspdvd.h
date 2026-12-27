/* Interface between the user interface (EBOOT) and the kernel module */
#ifndef PSPDVD_H
#define PSPDVD_H

typedef struct DvdStatus {
    int connected;          /* the PC has configured the drive */
    int ejected;            /* the PC has ejected the medium */
    unsigned int kb_read;   /* payload delivered to the PC */
    unsigned int errors;    /* read errors from the Memory Stick */
    unsigned int usb_retries; /* aborted USB transfers */
    unsigned int fail_sector; /* last read error: sector */
    int fail_code;          /* 0 = no read error */
} DvdStatus;

int dvdStart(const char *isoPath);
int dvdStop(void);
int dvdGetStatus(DvdStatus *status);

#endif
