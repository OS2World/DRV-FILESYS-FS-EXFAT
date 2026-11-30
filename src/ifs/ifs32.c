/*
 * ifs32.c - the 16-bit helpers of the 32-bit entry points (ifs32c.c): transfer blocks, and the calls of FS_READ,
 * FS_WRITE and FS_CHGFILEPTRL on their copies of the kernel's structures.
 *
 * ow32_down is called by thunk32.asm: it must be a NEAR function in the code segment _TEXT, so this file is compiled
 * with -nt=_TEXT.  It runs on the thunk stack (SS != DS) with DS = DGROUP.
 *
 * A request can wait for the disk, and the kernel can then let another one in.  So every request takes a transfer
 * block of its own; the lists below are only changed between two points where this code can wait.
 *
 * Copyright (c) 2026 OS2World.  License: see LICENSE (GNU LGPL 2.1).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dos.h>

#define INCL_DOS
#define INCL_DOSDEVIOCTL
#define INCL_DOSDEVICES
#define INCL_DOSERRORS

#include "os2.h"
#include "portable.h"
#include "fat32ifs.h"
#include "ifs32io.h"

#define MAX_BLOCKS   32         /* requests inside the 32-bit read, write and seek entries at the same time */
#define KEEP_BLOCKS  4          /* free blocks kept for the next requests                                  */

/* the layout shared with the 32-bit code must be that of the real structures */
typedef char check_sffsi[sizeof(struct sffsi) == XIO_SFFSI_BYTES ? 1 : -1];
typedef char check_sffsd[sizeof(struct sffsd) == XIO_SFFSD_BYTES ? 1 : -1];

static struct xio far *freeBlocks;
static USHORT freeCount, blockCount;
static USHORT blockSel[MAX_BLOCKS];     /* the selectors of all blocks, 0 = unused */

/* is p in one of our transfer blocks?  MY_PROBEBUF (fat32a.c) asks: it checks that the PROGRAM may use a buffer,
   and these buffers belong to the driver. */
int Ifs32OwnsBuffer(char far *p)
{
    USHORT sel = SELECTOROF(p), i;

    if (!sel) return 0;
    for (i = 0; i < MAX_BLOCKS; i++)
        if (blockSel[i] == sel) return 1;
    return 0;
}

static struct xio far *GetBlock(void)
{
    struct xio far *x;
    USHORT i;

    if (freeBlocks)
    {
        x = freeBlocks;
        freeBlocks = (struct xio far *)x->next;
        freeCount--;
        return x;
    }
    if (blockCount >= MAX_BLOCKS)
        return NULL;
    blockCount++;                       /* reserve before gdtAlloc, which can wait */
    x = (struct xio far *)gdtAlloc(sizeof(struct xio), FALSE);
    if (!x)
    {
        blockCount--;
        return NULL;
    }
    for (i = 0; i < MAX_BLOCKS; i++)
        if (!blockSel[i])
        {
            blockSel[i] = SELECTOROF(x);
            break;
        }
    return x;
}

static void PutBlock(struct xio far *x)
{
    USHORT i, sel = SELECTOROF(x);

    if (freeCount < KEEP_BLOCKS)
    {
        x->next = (ULONG)freeBlocks;
        freeBlocks = x;
        freeCount++;
        return;
    }
    for (i = 0; i < MAX_BLOCKS; i++)
        if (blockSel[i] == sel)
        {
            blockSel[i] = 0;
            break;
        }
    freeseg(x);
    blockCount--;
}

/* a disk opened in sector mode counts transfers in sectors */
static ULONG TransferUnit(struct xio far *x)
{
    struct sffsi far *psffsi = (struct sffsi far *)x->sffsi;
    struct sffsd far *psffsd = (struct sffsd far *)x->sffsd;

    if (psffsi->sfi_mode & OPEN_FLAGS_DASD)
    {
        POPENINFO pOpenInfo = GetOpenInfo(psffsd);

        if (pOpenInfo && pOpenInfo->fSectorMode)
        {
            PVOLINFO pVolInfo = GetVolInfoSF(psffsd);

            if (pVolInfo)
                return pVolInfo->BootSect.bpb.BytesPerSector;
        }
    }
    return 1;
}

unsigned long __near __cdecl ow32_down(unsigned short op, unsigned long arg)
{
    struct xio far *x = (struct xio far *)arg;

    switch (op)
    {
    case XIO_GET:
        return (unsigned long)(void far *)GetBlock();

    case XIO_PUT:
        PutBlock(x);
        return 0;

    case XIO_UNIT:
        return TransferUnit(x);

    case XIO_READ:
        return (USHORT)FS_READ((struct sffsi far *)x->sffsi, (struct sffsd far *)x->sffsd, (char far *)x->data,
                               (unsigned short far *)&x->len, x->ioflag);

    case XIO_WRITE:
        return (USHORT)FS_WRITE((struct sffsi far *)x->sffsi, (struct sffsd far *)x->sffsd, (char far *)x->data,
                                (unsigned short far *)&x->len, x->ioflag);

    case XIO_SEEK:
        return (USHORT)FS_CHGFILEPTRL((struct sffsi far *)x->sffsi, (struct sffsd far *)x->sffsd,
                                      *(LONGLONG far *)&x->offlo, x->method, x->ioflag);
    }
    return ERROR_NOT_SUPPORTED;
}
