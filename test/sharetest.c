/* sharetest.c - a file opened a second time while it is being written (exFAT).
   sharetest <folder> [existing contiguous file, made by another system]
   sharetest -replace <existing file>    replace it through a second handle while it is open (it ends up 5000 bytes)
   Every case runs the OS/2 calls in a fixed order, then reads the file again and compares every byte.
   It writes into <folder> and, with the second argument, appends 192 KB to that file: use a test disk only.
   Build: gcc -Zomf -O1 -Wall -o sharetest.exe sharetest.c
   Copyright (c) 2026 OS2World.  License: see LICENSE (GNU LGPL 2.1). */
#define INCL_DOS
#include <os2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PIECE 65536UL                 /* two clusters of 32 KB */

static unsigned char *want, *got;
static ULONG cap;
static int failed;
static char path[300];

static unsigned char pat(ULONG off, int c)
{
    return (unsigned char)(((off * 2654435761UL) + c * 97 + (off >> 15) * 131) >> 11);
}

static void fail(const char *what, APIRET rc)
{
    printf("    %s: rc=%lu\n", what, rc);
    failed = 1;
}

static HFILE openw(void)
{
    HFILE h = 0;
    ULONG action;
    APIRET rc = DosOpen((PCSZ)path, &h, &action, 0, 0, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                        OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, NULL);
    if (rc) fail("open for writing", rc);
    return h;
}

static HFILE openw_existing(void)
{
    HFILE h = 0;
    ULONG action;
    APIRET rc = DosOpen((PCSZ)path, &h, &action, 0, 0, OPEN_ACTION_OPEN_IF_EXISTS,
                        OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, NULL);
    if (rc) fail("second open for writing", rc);
    return h;
}

static HFILE openr(void)
{
    HFILE h = 0;
    ULONG action;
    APIRET rc = DosOpen((PCSZ)path, &h, &action, 0, 0, OPEN_ACTION_OPEN_IF_EXISTS,
                        OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, NULL);
    if (rc) fail("second open", rc);
    return h;
}

static void shut(HFILE h, const char *who)
{
    APIRET rc = DosClose(h);
    if (rc) fail(who, rc);
}

/* write want[off .. off+n) at the current position */
static void put(HFILE h, ULONG off, ULONG n)
{
    ULONG done = 0;
    APIRET rc = DosWrite(h, want + off, n, &done);
    if (rc || done != n) {
        printf("    write at %lu: rc=%lu, %lu of %lu bytes\n", off, rc, done, n);
        failed = 1;
    }
}

static void verify(ULONG size)
{
    HFILE h = 0;
    ULONG action, done = 0, total = 0, i, bad = 0, first = 0;
    FILESTATUS3 st;
    APIRET rc = DosOpen((PCSZ)path, &h, &action, 0, 0, OPEN_ACTION_OPEN_IF_EXISTS,
                        OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, NULL);
    if (rc) { fail("open to verify", rc); return; }
    rc = DosQueryFileInfo(h, FIL_STANDARD, &st, sizeof st);
    if (rc) fail("query size", rc);
    memset(got, 0xA5, size);
    while (total < size) {
        ULONG n = size - total > 32768 ? 32768 : size - total;
        rc = DosRead(h, got + total, n, &done);
        if (rc) { fail("read to verify", rc); break; }
        if (!done) break;
        total += done;
    }
    DosClose(h);
    for (i = 0; i < total; i++)
        if (got[i] != want[i]) { if (!bad) first = i; bad++; }
    if (st.cbFile != size || total != size || bad) {
        printf("    size %lu (expected %lu), read %lu, wrong bytes %lu (first at %lu)\n",
               st.cbFile, size, total, bad, first);
        failed = 1;
    }
}

static int run, passed;

static void begin(const char *dir, const char *name, int c)
{
    ULONG i;
    sprintf(path, "%s\\%s.bin", dir, name);
    for (i = 0; i < cap; i++) want[i] = pat(i, c);
    failed = 0;
}

static void end(const char *name, const char *text)
{
    run++;
    if (!failed) passed++;
    printf("%s %s: %s\n", failed ? "FAIL" : "PASS", name, text);
    fflush(stdout);
}

int main(int argc, char **argv)
{
    HFILE w, r, r2;
    ULONG done, action, n, i;
    ULONG newpos;
    FILESTATUS3 st;
    APIRET rc;

    if (argc < 2) { printf("usage: sharetest <folder> [contiguous file]\n"); return 2; }
    cap = 8UL * 1024 * 1024;
    want = malloc(cap);
    got = malloc(cap);
    if (!want || !got) return 2;
    if (argc == 3 && !strcmp(argv[1], "-replace")) {
        sprintf(path, "%s", argv[2]);
        for (i = 0; i < cap; i++) want[i] = pat(i, 12);
        failed = 0;
        r = openr();
        w = openw(); put(w, 0, 5000);
        shut(w, "close the replacing handle"); shut(r, "close reader");
        verify(5000);
        end("L", "an existing file replaced while a reader has it open");
        return passed == run ? 0 : 1;
    }

    DosCreateDir((PCSZ)argv[1], NULL);

    begin(argv[1], "a", 1);
    w = openw(); put(w, 0, PIECE);
    r = openr(); shut(r, "close reader");
    put(w, PIECE, PIECE); shut(w, "close writer");
    verify(2 * PIECE);
    end("A", "opened and closed by a reader in the middle of writing");

    begin(argv[1], "b", 2);
    w = openw(); put(w, 0, PIECE); put(w, PIECE, PIECE);
    r = openr(); shut(r, "close reader");
    shut(w, "close writer");
    verify(2 * PIECE);
    end("B", "opened and closed by a reader just before the writer closes");

    begin(argv[1], "c", 3);
    w = openw(); put(w, 0, PIECE);
    r = openr();
    put(w, PIECE, PIECE); put(w, 2 * PIECE, 5000); shut(w, "close writer");
    shut(r, "close reader");
    verify(2 * PIECE + 5000);
    end("C", "the reader stays open and closes after the writer");

    begin(argv[1], "d", 4);
    w = openw(); put(w, 0, PIECE);
    r = openr();
    done = 0; rc = DosRead(r, got, PIECE, &done);
    if (rc) fail("reader's first read", rc);
    n = done;
    if (done && memcmp(got, want, done)) { printf("    reader got wrong data\n"); failed = 1; }
    put(w, PIECE, PIECE);
    done = 0; rc = DosRead(r, got + n, PIECE, &done);
    if (rc) fail("reader's second read", rc);
    if (done && memcmp(got + n, want + n, done)) { printf("    reader got wrong data later\n"); failed = 1; }
    printf("    (reader saw %lu, then %lu more bytes)\n", n, done);
    r2 = openr();
    put(w, 2 * PIECE, PIECE);
    shut(r2, "close second reader"); shut(r, "close reader");
    put(w, 3 * PIECE, PIECE); shut(w, "close writer");
    verify(4 * PIECE);
    end("D", "two readers, reading while the file grows");

    begin(argv[1], "e", 5);
    w = openw();
    for (i = 0; i < 40; i++) {
        put(w, i * PIECE, PIECE);
        r = openr(); shut(r, "close reader");
    }
    shut(w, "close writer");
    verify(40 * PIECE);
    end("E", "40 pieces, a reader opens and closes after each one");

    begin(argv[1], "f", 6);
    w = openw(); put(w, 0, PIECE);
    rc = DosResetBuffer(w); if (rc) fail("commit", rc);
    put(w, PIECE, PIECE);
    r = openr(); shut(r, "close reader");
    put(w, 2 * PIECE, PIECE); shut(w, "close writer");
    verify(3 * PIECE);
    end("F", "saved once, written on, then opened by a reader (disk entry is out of date)");

    begin(argv[1], "h", 8);
    w = openw();
    r = openw_existing();
    put(w, 0, 2 * PIECE);
    put(r, 0, 100);                    /* the second handle rewrites the start: the file must not shrink */
    shut(r, "close second writer"); shut(w, "close writer");
    verify(2 * PIECE);
    end("H", "two writing handles, the second one rewrites the first bytes");

    begin(argv[1], "i", 9);
    w = openw(); put(w, 0, 2 * PIECE);
    r = openw();                       /* replace while the first handle is open */
    put(r, 0, 5000);
    shut(r, "close the replacing handle"); shut(w, "close the first handle");
    verify(5000);
    end("I", "replaced by a second handle while open");

    begin(argv[1], "j", 10);
    w = openw();
    r = openw_existing();
    put(w, 0, PIECE);
    newpos = 0; memset(&st, 0, sizeof st);
    rc = DosQueryFileInfo(r, FIL_STANDARD, &st, sizeof st); if (rc) fail("query size, second handle", rc);
    rc = DosSetFilePtr(r, 0, FILE_END, &newpos); if (rc) fail("seek to the end, second handle", rc);
    if (st.cbFile != PIECE || newpos != PIECE) {
        printf("    second handle: size %lu, end %lu (expected %lu)\n", st.cbFile, newpos, PIECE);
        failed = 1;
    }
    put(r, PIECE, PIECE);              /* appends */
    shut(w, "close first writer"); shut(r, "close second writer");
    verify(2 * PIECE);
    end("J", "a second handle asks for the size, seeks to the end and appends");

    begin(argv[1], "k", 11);
    w = openw(); put(w, 0, 2 * PIECE);
    r = openw_existing();
    rc = DosSetFileSize(r, 1000); if (rc) fail("shorten through the second handle", rc);
    memset(&st, 0, sizeof st);
    rc = DosQueryFileInfo(w, FIL_STANDARD, &st, sizeof st); if (rc) fail("query size, first handle", rc);
    if (st.cbFile != 1000) { printf("    first handle sees size %lu (expected 1000)\n", st.cbFile); failed = 1; }
    shut(r, "close second handle"); shut(w, "close first handle");
    verify(1000);
    end("K", "shortened through a second handle");

    if (argc > 2) {
        ULONG old = 0, total = 0;
        sprintf(path, "%s", argv[2]);
        failed = 0;
        rc = DosOpen((PCSZ)path, &w, &action, 0, 0, OPEN_ACTION_OPEN_IF_EXISTS,
                     OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, NULL);
        if (rc) fail("open the existing file", rc);
        else {
            DosQueryFileInfo(w, FIL_STANDARD, &st, sizeof st);
            old = st.cbFile;
            if (old + 3 * PIECE > cap) { printf("    file too large for this test\n"); return 2; }
            while (total < old) {
                n = old - total > 32768 ? 32768 : old - total;
                if (DosRead(w, want + total, n, &done) || !done) { fail("read the existing file", 1); break; }
                total += done;
            }
            for (i = old; i < old + 3 * PIECE; i++) want[i] = pat(i, 7);
            rc = DosSetFilePtr(w, 0, FILE_END, &newpos); if (rc) fail("seek to the end", rc);
            put(w, old, PIECE);
            r = openr(); shut(r, "close reader");
            put(w, old + PIECE, PIECE); put(w, old + 2 * PIECE, PIECE);
            shut(w, "close writer");
            verify(old + 3 * PIECE);
        }
        end("G", "append to a file made by another system, opened by a reader meanwhile");
    }

    printf("RESULT: %d of %d cases passed\n", passed, run);
    return passed == run ? 0 : 1;
}
