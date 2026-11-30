/*
 * ifs32io.h - what the 32-bit entry points (ifs32c.c, wcc386) and their 16-bit helpers (ifs32.c, wcc) share.
 *
 * The 32-bit entry points do not hand the kernel's flat pointers to the 16-bit file system.  Each request gets a
 * transfer block in a 16-bit segment of its own: copies of the kernel's open file structures and a data buffer.  The
 * 16-bit code works on the copies, and the 32-bit code moves the data and the changes back.
 *
 * Copyright (c) 2026 OS2World.  License: see LICENSE (GNU LGPL 2.1).
 */
#ifndef IFS32IO_H_INCLUDED
#define IFS32IO_H_INCLUDED

#define XIO_SFFSI_BYTES   58            /* sizeof(struct sffsi), packed; ifs32.c checks it             */
#define XIO_SFFSD_BYTES   30            /* sizeof(struct sffsd)                                        */
#define XIO_DATA_BYTES    0x8000UL      /* most bytes moved by one call of FS_READ or FS_WRITE         */

/* operations of ow32_down: 16-bit code run for the 32-bit entry points */
#define XIO_GET     1       /* a new or free transfer block; returns its 16:16 address, 0 = no memory  */
#define XIO_PUT     2       /* give the block back; the argument is its 16:16 address, also below      */
#define XIO_UNIT    3       /* bytes per unit of the transfer length: 1, or the sector size            */
#define XIO_READ    4       /* FS_READ on the copies                                                   */
#define XIO_WRITE   5       /* FS_WRITE                                                                */
#define XIO_SEEK    6       /* FS_CHGFILEPTRL                                                          */

#pragma pack(push, 1)
struct xio {
    unsigned char  sffsi[XIO_SFFSI_BYTES];
    unsigned char  sffsd[XIO_SFFSD_BYTES];
    unsigned short len;             /* FS_READ and FS_WRITE: units wanted, then units done             */
    unsigned short ioflag;
    unsigned long  offlo, offhi;    /* seek: the 64-bit offset                                         */
    unsigned short method;          /* seek: from the start, the position or the end                   */
    unsigned long  next;            /* 16-bit side only: the list of free blocks                       */
    unsigned char  data[XIO_DATA_BYTES];
};
#pragma pack(pop)

#endif
