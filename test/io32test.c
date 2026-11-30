/* io32test.c - seeks, reads and writes on an exFAT drive: the paths of EXFAT.IFS 0.2a1 that go through the 32-bit
   entry points (FS32_CHGFILEPTRL, FS32_READ, FS32_WRITE).
   usage: io32test <directory on the drive> [steps]     e.g.  io32test E:\io32
   Steps are run one after another and announced BEFORE they run, so that the last line shows where a crash happened:
     1 one small write and read     2 sizes around the 32 KB pieces      3 one large write and read
     4 seeks and random reads       5 buffers in high memory             6 four threads
   steps = highest step to run (default 6).  Files are left on the drive for checking on another computer;
   "io32test <dir> clean" deletes them. *
 * Copyright (c) 2026 OS2World.  License: see LICENSE (GNU LGPL 2.1).
 */
#define INCL_DOS
#define INCL_DOSERRORS
#include <os2.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef OBJ_ANY
#define OBJ_ANY 0x00000400
#endif

static int bad = 0;
static char dir[200];
#define CHECK(c, ...) do { if (!(c)) { printf("  <<< BAD: "); printf(__VA_ARGS__); printf("\n"); bad++; } } while (0)

/* the content of a file is a function of the file's number and the offset, so any piece can be checked alone */
static unsigned char Pat(unsigned long file, unsigned long long off)
{
    unsigned long x = (unsigned long)off * 2654435761UL + file * 97UL + (unsigned long)(off >> 15) * 131UL;
    return (unsigned char)(x >> 11);
}

static void Fill(unsigned char *p, unsigned long file, unsigned long long off, ULONG n)
{
    ULONG i;
    for (i = 0; i < n; i++) p[i] = Pat(file, off + i);
}

static long FirstWrong(const unsigned char *p, unsigned long file, unsigned long long off, ULONG n)
{
    ULONG i;
    for (i = 0; i < n; i++)
        if (p[i] != Pat(file, off + i)) return (long)i;
    return -1;
}

static const char *Path(const char *name)
{
    static __thread char p[260];
    sprintf(p, "%s\\%s", dir, name);
    return p;
}

static APIRET Open(const char *name, int create, HFILE *h)
{
    ULONG action = 0;
    LONGLONG zero = 0;          /* a 64-bit integer with this compiler */

    return DosOpenL((PCSZ)Path(name), h, &action, zero, FILE_NORMAL,
                    create ? OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS : OPEN_ACTION_OPEN_IF_EXISTS,
                    OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, NULL);
}

static APIRET Seek(HFILE h, long long to, ULONG method, long long *now)
{
    LONGLONG n = 0;
    APIRET rc;

    rc = DosSetFilePtrL(h, to, method, &n);
    if (now) *now = n;
    return rc;
}

static unsigned long long SizeOf(HFILE h)
{
    FILESTATUS3L s;

    memset(&s, 0, sizeof s);
    if (DosQueryFileInfo(h, FIL_STANDARDL, &s, sizeof s)) return ~0ULL;
    return (unsigned long long)s.cbFile;
}

/* write n bytes at the current position in one call and check what DosWrite and the position say */
static void WriteChunk(HFILE h, unsigned long file, unsigned long long off, ULONG n, unsigned char *buf)
{
    ULONG done = 0xFFFFFFFF;
    long long pos = -1;
    APIRET rc;

    Fill(buf, file, off, n);
    rc = DosWrite(h, buf, n, &done);
    CHECK(rc == 0 && done == n, "write of %lu at %llu: rc=%lu done=%lu", n, off, rc, done);
    rc = Seek(h, 0, FILE_CURRENT, &pos);
    CHECK(rc == 0 && pos == (long long)(off + n), "position after the write: rc=%lu %lld, expected %llu", rc, pos, off + n);
}

static void ReadChunk(HFILE h, unsigned long file, unsigned long long off, ULONG n, ULONG expect, unsigned char *buf)
{
    ULONG done = 0xFFFFFFFF;
    APIRET rc;
    long w;

    memset(buf, 0xA5, n);
    rc = DosRead(h, buf, n, &done);
    CHECK(rc == 0 && done == expect, "read of %lu at %llu: rc=%lu done=%lu, expected %lu", n, off, rc, done, expect);
    if (rc == 0 && done == expect) {
        w = FirstWrong(buf, file, off, done);
        CHECK(w < 0, "read of %lu at %llu: wrong byte at +%ld", n, off, w);
        if (done < n) CHECK(buf[done] == 0xA5, "read of %lu at %llu wrote past what it returned", n, off);
    }
}

static const ULONG sizes[] = { 1, 7, 511, 512, 513, 4096, 32767, 32768, 32769, 65535, 65536, 65537, 100000, 3 };
#define NSIZES (sizeof sizes / sizeof sizes[0])

/* several file sizes written piece by piece, read back in other pieces */
static unsigned long long WriteSizes(const char *name, unsigned long file, unsigned char *buf)
{
    HFILE h;
    unsigned long long off = 0;
    unsigned i;
    APIRET rc = Open(name, 1, &h);

    CHECK(rc == 0, "create %s rc=%lu", name, rc);
    if (rc) return 0;
    for (i = 0; i < NSIZES; i++) {
        WriteChunk(h, file, off, sizes[i], buf);
        off += sizes[i];
    }
    CHECK(SizeOf(h) == off, "size %llu, expected %llu", SizeOf(h), off);
    DosClose(h);
    rc = Open(name, 0, &h);
    CHECK(rc == 0, "reopen rc=%lu", rc);
    if (rc) return off;
    CHECK(SizeOf(h) == off, "size after reopening %llu, expected %llu", SizeOf(h), off);
    {
        unsigned long long at = 0;
        for (i = NSIZES; i-- > 0 && !bad; ) {           /* the same sizes backwards */
            ReadChunk(h, file, at, sizes[i], sizes[i], buf);
            at += sizes[i];
        }
    }
    ReadChunk(h, file, off, 100, 0, buf);               /* at the end: nothing */
    DosClose(h);
    return off;
}

static void Worker(void *arg)
{
    int me = (int)(long)arg;
    unsigned char *buf = malloc(100000);
    char name[32];
    int round;

    sprintf(name, "thread%d.bin", me);
    for (round = 0; round < 8 && !bad; round++) {
        HFILE h;
        unsigned long long off = 0;
        int i;
        if (Open(name, 1, &h)) { CHECK(0, "thread %d create", me); break; }
        for (i = 0; i < 20 && !bad; i++) {
            ULONG n = 1 + (ULONG)((i * 7919 + me * 104729 + round * 31) % 90000);
            WriteChunk(h, 100 + me, off, n, buf);
            off += n;
        }
        Seek(h, 0, FILE_BEGIN, NULL);
        off = 0;
        for (i = 0; i < 20 && !bad; i++) {
            ULONG n = 1 + (ULONG)((i * 7919 + me * 104729 + round * 31) % 90000);
            ReadChunk(h, 100 + me, off, n, n, buf);
            off += n;
        }
        DosClose(h);
    }
    free(buf);
}

#define STEP(k, text) if (last < k) goto finished; printf("step %d: %s\n", k, text); DosSleep(300)

int main(int argc, char **argv)
{
    static unsigned char buf[200000];
    unsigned char *big = NULL;
    unsigned long long total = 0;
    int last = 6, i;
    HFILE h;
    APIRET rc;
    long long pos;
    const ULONG bigSize = 3 * 1024 * 1024 + 12345;

    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) { printf("usage: io32test <directory> [last step | clean]\n"); return 2; }
    strcpy(dir, argv[1]);
    if (argc > 2 && !strcmp(argv[2], "clean")) {
        const char *f[] = { "small.bin", "sizes.bin", "big.bin", "high.bin", "thread0.bin", "thread1.bin",
                            "thread2.bin", "thread3.bin" };
        for (i = 0; i < 8; i++) DosDelete((PCSZ)Path(f[i]));
        DosDeleteDir((PCSZ)dir);
        printf("cleaned\n");
        return 0;
    }
    if (argc > 2) last = atoi(argv[2]);
    rc = DosCreateDir((PCSZ)dir, NULL);
    printf("directory %s: rc=%lu\n", dir, rc);

    STEP(1, "one small write, a seek to the start and a read");
    rc = Open("small.bin", 1, &h);
    CHECK(rc == 0, "create rc=%lu", rc);
    if (rc) goto finished;
    WriteChunk(h, 1, 0, 100, buf);
    rc = Seek(h, 0, FILE_BEGIN, &pos);
    CHECK(rc == 0 && pos == 0, "seek rc=%lu pos=%lld", rc, pos);
    ReadChunk(h, 1, 0, 100, 100, buf);
    DosClose(h);
    if (bad) goto finished;

    STEP(2, "pieces of many sizes, also around 32 KB and 64 KB");
    total = WriteSizes("sizes.bin", 2, buf);
    printf("  %llu bytes\n", total);
    if (bad) goto finished;

    STEP(3, "one write and one read of 3 MB");
    big = malloc(bigSize);
    CHECK(big != NULL, "memory");
    if (!big) goto finished;
    rc = Open("big.bin", 1, &h);
    CHECK(rc == 0, "create rc=%lu", rc);
    if (rc) goto finished;
    WriteChunk(h, 3, 0, bigSize, big);
    CHECK(SizeOf(h) == bigSize, "size %llu", SizeOf(h));
    DosClose(h);
    rc = Open("big.bin", 0, &h);
    ReadChunk(h, 3, 0, bigSize, bigSize, big);
    DosClose(h);
    if (bad) goto finished;

    STEP(4, "seeks (all three kinds, negative, past the end, above 2 GB) and 300 random reads");
    rc = Open("big.bin", 0, &h);
    CHECK(rc == 0, "open rc=%lu", rc);
    if (rc) goto finished;
    rc = Seek(h, 1000, FILE_BEGIN, &pos);   CHECK(rc == 0 && pos == 1000, "begin: rc=%lu %lld", rc, pos);
    rc = Seek(h, 234, FILE_CURRENT, &pos);  CHECK(rc == 0 && pos == 1234, "current: rc=%lu %lld", rc, pos);
    rc = Seek(h, -34, FILE_CURRENT, &pos);  CHECK(rc == 0 && pos == 1200, "current back: rc=%lu %lld", rc, pos);
    rc = Seek(h, -10, FILE_END, &pos);      CHECK(rc == 0 && pos == (long long)bigSize - 10, "end: rc=%lu %lld", rc, pos);
    ReadChunk(h, 3, bigSize - 10, 100, 10, buf);
    rc = Seek(h, -1, FILE_BEGIN, &pos);     CHECK(rc == ERROR_NEGATIVE_SEEK, "negative: rc=%lu", rc);
    rc = Seek(h, 0x90000000LL, FILE_BEGIN, &pos);
    printf("  seek to 2.25 GB: rc=%lu position %lld\n", rc, pos);
    CHECK(rc == 0 && pos == 0x90000000LL, "above 2 GB");
    ReadChunk(h, 3, 0x90000000ULL, 100, 0, buf);
    {
        unsigned long r = 12345;
        for (i = 0; i < 300 && !bad; i++) {
            ULONG at, n, expect;
            r = r * 1103515245UL + 12345UL; at = (r >> 3) % bigSize;
            r = r * 1103515245UL + 12345UL; n = 1 + (r >> 5) % 120000;
            expect = n > bigSize - at ? bigSize - at : n;
            rc = Seek(h, at, FILE_BEGIN, &pos);
            CHECK(rc == 0 && pos == (long long)at, "random seek rc=%lu", rc);
            ReadChunk(h, 3, at, n, expect, buf);
        }
    }
    DosClose(h);
    if (bad) goto finished;

    STEP(5, "write and read with buffers in high memory");
    {
        PVOID high = NULL;
        ULONG n = 1024 * 1024 + 100;
        rc = DosAllocMem(&high, n, PAG_READ | PAG_WRITE | PAG_COMMIT | OBJ_ANY);
        printf("  buffer at %p (rc=%lu)%s\n", high, rc,
               rc == 0 && (ULONG)high >= 0x20000000UL ? "" : "  - NOT above 512 MB on this system");
        if (!rc) {
            rc = Open("high.bin", 1, &h);
            WriteChunk(h, 5, 0, n, high);
            Seek(h, 0, FILE_BEGIN, NULL);
            ReadChunk(h, 5, 0, n, n, high);
            DosClose(h);
            DosFreeMem(high);
        }
    }
    if (bad) goto finished;

    STEP(6, "four threads, each writing and reading its own file");
    {
        TID t[4];
        for (i = 0; i < 4; i++) t[i] = _beginthread(Worker, NULL, 65536, (void *)(long)i);
        for (i = 0; i < 4; i++) { TID x = t[i]; DosWaitThread(&x, DCWW_WAIT); }
    }

finished:
    printf(bad ? "RESULT: %d BAD\n" : "RESULT: all good (%d bad)\n", bad);
    return bad ? 1 : 0;
}
