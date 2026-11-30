/* wfile.c - one file operation per run, through the OS/2 call itself, for the exFAT Windows-file tests.
   Copyright (c) 2026 OS2World.  License: see LICENSE (GNU LGPL 2.1).
   wfile copy <from> <to>     DosCopy, replace an existing target (the file system's FS_COPY)
   wfile size <file> <bytes>  DosSetFileSize
   wfile replace <file>       open with replace (truncate) and write 5 bytes
   wfile del <file>           DosForceDelete */
#define INCL_DOS
#include <os2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    APIRET rc = 0;
    HFILE h;
    ULONG action, done;

    if (argc == 4 && !strcmp(argv[1], "copy")) {
        rc = DosCopy((PCSZ)argv[2], (PCSZ)argv[3], DCPY_EXISTING);
        printf("DosCopy %s -> %s: rc=%lu\n", argv[2], argv[3], rc);
    } else if (argc == 4 && !strcmp(argv[1], "size")) {
        rc = DosOpen((PCSZ)argv[2], &h, &action, 0, 0, OPEN_ACTION_OPEN_IF_EXISTS,
                     OPEN_SHARE_DENYREADWRITE | OPEN_ACCESS_READWRITE, NULL);
        printf("DosOpen: rc=%lu\n", rc);
        if (!rc) {
            rc = DosSetFileSize(h, strtoul(argv[3], NULL, 0));
            printf("DosSetFileSize %s: rc=%lu\n", argv[3], rc);
            DosClose(h);
        }
    } else if (argc == 3 && !strcmp(argv[1], "replace")) {
        rc = DosOpen((PCSZ)argv[2], &h, &action, 0, FILE_NORMAL,
                     OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                     OPEN_SHARE_DENYREADWRITE | OPEN_ACCESS_READWRITE, NULL);
        printf("DosOpen replace: rc=%lu action=%lu\n", rc, action);
        if (!rc) {
            rc = DosWrite(h, "small", 5, &done);
            printf("DosWrite: rc=%lu done=%lu\n", rc, done);
            DosClose(h);
        }
    } else if (argc == 3 && !strcmp(argv[1], "del")) {
        rc = DosForceDelete((PCSZ)argv[2]);
        printf("DosForceDelete %s: rc=%lu\n", argv[2], rc);
    } else {
        puts("usage: wfile copy <from> <to> | size <file> <bytes> | replace <file> | del <file>");
        return 2;
    }
    return rc ? 1 : 0;
}
