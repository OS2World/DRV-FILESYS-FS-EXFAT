/*
 * ifs32c.c - the 32-bit entry points of the file system (wcc386, flat model, cdecl = system linkage).
 *
 * Because the module exports FS32_ATTRIBUTE, the kernel does file seeks and file I/O through these entry points, with
 * flat pointers and 64-bit offsets.  The file system itself is 16-bit code: each entry copies what the 16-bit function
 * needs into a transfer block (ifs32io.h), goes down with ow32_call16 (thunk32.asm), which runs ow32_down (ifs32.c),
 * and brings the results back.  All other FS_* functions are still called by the kernel as before.
 *
 * Built with -zl: no C library.
 *
 * Copyright (c) 2026 OS2World.  License: see LICENSE (GNU LGPL 2.1).
 */
#include "ifs32io.h"

#define ERROR_NOT_ENOUGH_MEMORY      8
#define ERROR_NOT_SUPPORTED         50
#define ERROR_INVALID_PARAMETER     87
#define ERROR_PROTECTION_VIOLATION 115

/* thunk32.asm */
extern unsigned long ow32_call16(unsigned long op, unsigned long arg);

/* kernel exports (KEE) */
extern unsigned long KernSelToFlat(unsigned long addr16);
extern unsigned long KernCopyIn(void *kernelTo, const void *userFrom, unsigned long cb);
extern unsigned long KernCopyOut(void *userTo, const void *kernelFrom, unsigned long cb);

/* The kernel's open file structures as they were when the block was loaded: only bytes the 16-bit code changed are
   written back, so what the kernel changes meanwhile (the 16-bit code can wait for the disk) is not overwritten. */
struct snapshot {
    unsigned char sffsi[XIO_SFFSI_BYTES];
    unsigned char sffsd[XIO_SFFSD_BYTES];
};

static void Load(struct xio *x, struct snapshot *s, const unsigned char *psffsi, const unsigned char *psffsd)
{
    unsigned long i;

    for (i = 0; i < XIO_SFFSI_BYTES; i++) x->sffsi[i] = s->sffsi[i] = psffsi[i];
    for (i = 0; i < XIO_SFFSD_BYTES; i++) x->sffsd[i] = s->sffsd[i] = psffsd[i];
}

static void Store(const struct xio *x, const struct snapshot *s, unsigned char *psffsi, unsigned char *psffsd)
{
    unsigned long i;

    for (i = 0; i < XIO_SFFSI_BYTES; i++)
        if (x->sffsi[i] != s->sffsi[i]) psffsi[i] = x->sffsi[i];
    for (i = 0; i < XIO_SFFSD_BYTES; i++)
        if (x->sffsd[i] != s->sffsd[i]) psffsd[i] = x->sffsd[i];
}

/* FS32_READ and FS32_WRITE: *pcb counts bytes, or sectors for a disk opened in sector mode.  The 16-bit functions
   take at most 64 KB - 1, so a large request is done in pieces; it ends at the first short piece or error. */
static unsigned long Transfer(unsigned char *psffsi, unsigned char *psffsd, unsigned char *pvData, unsigned long *pcb,
                              unsigned long ioflag, int writing)
{
    struct snapshot snap;
    struct xio *x;
    unsigned long ref, unit, most, want = *pcb, done = 0, n, got, rc = 0;

    ref = ow32_call16(XIO_GET, 0);
    if (!ref) return ERROR_NOT_ENOUGH_MEMORY;
    x = (struct xio *)KernSelToFlat(ref);

    Load(x, &snap, psffsi, psffsd);
    unit = ow32_call16(XIO_UNIT, ref);
    most = unit ? XIO_DATA_BYTES / unit : 0;
    if (!most) rc = ERROR_INVALID_PARAMETER;

    while (!rc) {                           /* once also for a length of 0, which means something to FS_WRITE */
        n = want - done;
        if (n > most) n = most;
        Load(x, &snap, psffsi, psffsd);
        x->len = (unsigned short)n;
        x->ioflag = (unsigned short)ioflag;
        if (writing && n && KernCopyIn(x->data, pvData + done * unit, n * unit)) {
            rc = ERROR_PROTECTION_VIOLATION;
            break;
        }
        rc = ow32_call16(writing ? XIO_WRITE : XIO_READ, ref);
        got = x->len;
        Store(x, &snap, psffsi, psffsd);
        if (got > n) got = n;
        if (!writing && got && KernCopyOut(pvData + done * unit, x->data, got * unit)) {
            rc = ERROR_PROTECTION_VIOLATION;
            break;
        }
        done += got;
        if (got < n || done >= want) break;
    }
    *pcb = done;
    ow32_call16(XIO_PUT, ref);
    return rc;
}

unsigned long FS32_READ(void *psffsi, void *psffsd, void *pvData, unsigned long *pcb, unsigned long ioflag)
{
    return Transfer(psffsi, psffsd, pvData, pcb, ioflag, 0);
}

unsigned long FS32_WRITE(void *psffsi, void *psffsd, void *pvData, unsigned long *pcb, unsigned long ioflag)
{
    return Transfer(psffsi, psffsd, pvData, pcb, ioflag, 1);
}

/* the 64-bit offset arrives as two 32-bit values on the stack, low half first */
unsigned long FS32_CHGFILEPTRL(void *psffsi, void *psffsd, unsigned long offlo, unsigned long offhi,
                               unsigned long method, unsigned long ioflag)
{
    struct snapshot snap;
    struct xio *x;
    unsigned long ref, rc;

    ref = ow32_call16(XIO_GET, 0);
    if (!ref) return ERROR_NOT_ENOUGH_MEMORY;
    x = (struct xio *)KernSelToFlat(ref);
    Load(x, &snap, psffsi, psffsd);
    x->offlo = offlo;
    x->offhi = offhi;
    x->method = (unsigned short)method;
    x->ioflag = (unsigned short)ioflag;
    rc = ow32_call16(XIO_SEEK, ref);
    Store(x, &snap, psffsi, psffsd);
    ow32_call16(XIO_PUT, ref);
    return rc;
}

/* The kernel's file cache entry points: not supported, the kernel uses FS32_READ and FS32_WRITE instead. */
unsigned long FS32_READFILEATCACHE(void *psffsi, void *psffsd, unsigned long ioflag, unsigned long offlo,
                                   unsigned long offhi, unsigned long cb, void *ppCacheList)
{
    return ERROR_NOT_SUPPORTED;
}

unsigned long FS32_RETURNFILECACHE(void *pCacheList)
{
    return ERROR_NOT_SUPPORTED;
}
