/* Schnittstelle zwischen Oberflaeche (EBOOT) und Kernel-Modul */
#ifndef PSPDVD_H
#define PSPDVD_H

typedef struct DvdStatus {
    int connected;          /* PC hat das Laufwerk konfiguriert */
    int ejected;            /* PC hat das Medium ausgeworfen */
    unsigned int kb_read;   /* an den PC gelieferte Nutzdaten */
    unsigned int errors;    /* Lesefehler vom Memory Stick */
    unsigned int usb_retries; /* abgebrochene USB-Uebertragungen */
    unsigned int fail_sector; /* letzter Lesefehler: Sektor */
    int fail_code;          /* 0 = kein Lesefehler */
} DvdStatus;

int dvdStart(const char *isoPath);
int dvdStop(void);
int dvdGetStatus(DvdStatus *status);

#endif
