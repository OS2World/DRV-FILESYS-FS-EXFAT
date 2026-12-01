# Release 0.2a2 (2026-11-30), alpha

Fixes two ways 0.2a1 destroyed files. **Still open: saving a file can fail (below), the system halt, and the wrong data
on one USB drive** (both described under 0.2a1).

## Open: saving a file can fail

In the second of three stress runs of the released build (one program writing 120 files of 3,158,073 bytes, three listing
the folder and reading files), closing file 115 failed: `No such file or directory`. The file was not in the folder, and
97 clusters (one file) were newly lost. The other 114 files were correct before and after a reboot. The other two runs
wrote all 120 files correctly. The same message ended the failed runs of 0.2a1 and of the build without the folder lock.
**The cause is not known**; the folder was reused for the next run, so its entry was not examined.

## Tests of the released build

ArcaOS 5.1.2 virtual machine, one processor, lazy writing off, 2026-11-30.

* Stress test: 3 runs, 2 passed with all 120 files correct, 1 failed as above.
* Writes from four threads (`io32test` step 6), 3 runs: contents correct, no new lost clusters.
* `test\sharetest.c`: the 10 cases that need no existing file passed.
* `io32test` steps 1 to 5 and 7 files written with `dd`: passed, no new lost clusters.
* Not run with this build: the case that appends to a file made by Windows and the other tests on such files. The build
  before the folder lock passed copying and shortening a 2.9 MB file made by Windows, appending to such files, and
  replacing a small one while it was open. Deleting a large one was not repeated for either build.

## Fixed: folder updates are locked

A change to a folder reads a block, alters it and writes it back, and can wait for the disk in between. Nothing kept a
second change out, so it could write an older copy of the block over the first one's work. `ModifyDirectory` now takes a
lock (`GetDirAccess`; order: this lock, then the FAT lock). See the corrected description of the 0.2a1 problem below.

With the first fix below but without this lock, a stress test (one program writing, three listing and reading) still
failed: writing file 48 failed when it was closed, files 22 and 47, written without an error, were left empty (size 0,
no first cluster), and file 48 was gone. The entries on disk were the ones from just after the files were created, in
folder sectors shared with the files before them. The complete data of all three was on the disk as lost clusters. A
program that still has a file open when its writer closes it saves that file's folder entry again when it closes it,
which here happens while the writer is creating the next file.

## Fixed: files destroyed when a file was opened a second time

Both faults are in 0.2a1 (the second part of it is described below).

* **A second open reloaded the file from its folder entry.** The entry is only written when a file is saved, so it is
  old while the file is being written. The first cluster, the contiguous (`NoFatChain`) flag and the size were taken
  from it again, for all opens of the file. A writer then lost the connection to what it had written: wrong clusters at
  the start of the file, or a file with a size and no data. Replacing a file that was open could free the wrong space.
  Now a file that is already open keeps what the driver knows about it (`FS_OPENCREATE`).
* **Every open had its own idea of the size.** A change through one open did not reach the others. A second writing
  handle that rewrote the first 100 bytes of a 128 KB file cut the file to 100 bytes; "seek to the end" and a size
  query through it said 0; the open that saved last could write an old size. The size is now kept with the file and used
  by read, write, seek, set size, file information and save (`SyncSize`).

Test program: `test\sharetest.c`, which runs the calls in a fixed order.

# Release 0.2a1 (2026-11-30), alpha

Largest file: 4 GB - 1. **Serious problems are open: the driver destroys files, it halted a real
PC, changes to one folder at the same time can empty or lose files and lose disk space, and it saved wrong data on one
USB drive** (all below).

## Files destroyed while they are read during writing (added 2026-11-30; fixed in 0.2a2)

Test on the released 0.2a1 build: ArcaOS 5.1.2 virtual machine with one processor, lazy writing off. One program wrote
files of 3,158,073 bytes (97 clusters of 32 KB) one after another, in write sizes of 32 KB, 64 KB and 4 MB. At the
same time three others listed the folder again and again and read files in it, including the one being written.

* The writer got no error for the first 33 files. Writing file 34 failed when it was closed
  (`No such file or directory`).
* Of the 33 files, **29 were correct and 4 were not**: in two, the first 69 and 58 clusters held wrong data; two were
  listed with their full size but reading them returned nothing (on the disk they have no first cluster).
* **The damage is on the disk**, checked from Windows on a copy of the test disk.
* The data had been written and was then cut off from its file: the run left 418 more clusters marked used that
  belong to nothing, and each of them holds a correct piece of the test file. 418 is three files of 97 clusters (the
  two empty ones and file 34) plus the 69 and 58 replaced clusters.
* **Likely cause, as written then** (confirmed later, see 0.2a2 above): opening a file that is still being written makes the driver lose track of what it
  already wrote. The earlier releases were not tested.

**With 0.2a1, do not open a file on an exFAT drive while it is still being copied or saved.** This includes
programs that read new files on their own. It is not known that this avoids every case.

## Open: system halt on a real PC (added 2026-11-30)

0.2a1 stopped a real ArcaOS PC (kernel 14.204 SMP, several processors) with:

```text
The system detected an internal processing error at
location ##0168:fff14d53 - 000f:00013d53.
EXFAT: No Oldest entry found!
```

* **When:** during a test that wrote 3 MB files one after another to a USB drive; 290 files (about 0.9 GB) were
  complete and the next one was being written. The test folder had also been listed from a second remote session now
  and then during the run; whether that played a part is not known.
* **What the message means:** the driver keeps a cache of disk sectors with a list in order of use. When it needed a
  place in the full cache, the list said there was no oldest entry. The list was damaged, and the driver halts the
  system on purpose in that case (`fStoreSector`, `src\ifs\ifscache.c`).
* **The cause is not known.** It has been seen once and not reproduced yet. `ifscache.c` is the same in 0.1a1, 0.1a2,
  0.1a3 and 0.2a1; the earlier releases were not run in this test.
* **The files:** afterwards the volume was marked for repair, and Windows repaired it. All 290 completed files then
  matched their sources. The file being written was empty, and the repair saved its first 425,984 bytes (correct) in
  `FOUND.000`.


## Fixed: files made by Windows

Windows stores most files contiguously and sets the `NoFatChain` flag: such a file has no chain in the FAT. Only reading
and growing handled this. Found by reading the code and then confirmed on the virtual machine with 0.2a1 builds without
the fix, using a 2.9 MB file (89 clusters) written by Windows. The code concerned is the same in 0.1a3, where these
tests were **not** run.

* **Delete and overwrite** freed one cluster and lost the other 88. **Shortening** to 4 clusters freed one more and lost
  84. The code followed the empty FAT chain. (Left-over FAT entries could lead it into another file's clusters; the test
  volume had none, so that was not seen.) Now the run of clusters is freed in the allocation bitmap (`DeleteContiguous`,
  `DeleteFileClusters`), for delete, a replaced copy target, open with truncate, `DosSetFileSize` and remove directory.
  A file that loses all its clusters gets a normal FAT chain for what it receives next.
* **Copy within the volume (`DosCopy`, `FS_COPY`)** returned success, but: the new entry took the **name length, name
  checksum and entry count of the source**, so the file could not be opened by its name; it was marked contiguous
  although its clusters were scattered, so reading it as recorded would return other data; and 88 clusters were lost.
  The name fields came from the source for every copy, whoever made the source file. Now the new file keeps its own
  name fields and gets its own FAT chain.

## Folder updates are not locked: files emptied or lost, and lost disk space (fixed in 0.2a2)

**Corrected 2026-11-30.** This section said that several writes at the same time lose disk space and that the files read
back correctly. It is worse than that: **finished files can be left empty or disappear** (see "Folder updates are now
locked" above). The folder code is the same in 0.2a1; the test that showed the cause used a 0.2a2 development build.

What was seen with 0.2a1 and a build without the Windows-file fix: `io32test` steps 1 to 5 lose nothing. Step 6 (four
threads, each creating, replacing and writing its own file) lost 28 clusters in one run and 53 in another. All content
checks passed in those runs, and no cluster in use was found marked free. Not tested with 0.1a3.

The copy of the test volume also had 60 lost clusters before these tests, left by earlier runs of `io32test`.

## Wrong data on one USB drive (0.1a1, 0.1a3, 0.2a1; real hardware too)

Writing to a USB flash drive saved wrong data and reported success. The damaged places lie in the **last 7,680 bytes of
32 KB pieces of the file** (bytes 25,088 to 32,767 of a piece).

**On a real PC** (ArcaOS on a laptop with several processors, no virtual machine; added 2026-11-30). A 3 MB test file
was written ten times; all files were compared by MD5 after all writes were done. One flash drive, about 2 GB.

| Written in pieces of | 0.1a1 | 0.2a1 |
|---|---|---|
| 32 KB (6 files) | 6 damaged | 5 damaged |
| 64 KB (2 files) | 0 damaged | 2 damaged |
| 4 KB (1 file) | correct | correct |
| 4 MB: the whole file in one write (1 file) | correct | damaged |

In the six damaged files examined byte by byte (two of 0.1a1, four of 0.2a1) every damaged place was inside bytes
25,088 to 32,767 of a 32 KB piece; the longest was 7,680 bytes. The files written with 0.1a1 read back with the same
wrong contents after a reboot. Two files that were already on the drive did not change.

**In the virtual machine** (ArcaOS 5.1.2 in VirtualBox, USB drive passed through):

* **0.1a3 does this** (6 of 6 runs with 32 KB pieces; 64 KB, 4 KB and one large write were
  correct). 0.2a1 test builds do it too. Windows read the same wrong data from the drive, so it was written there.
* The same writes to a virtual SATA disk with an exact copy of the same exFAT volume (same partition start, size,
  cluster size and contents) were correct with 0.1a3 (also after a reboot) and with 0.2a1.
* A check in a 0.2a1 test build showed the driver's transfer buffer still correct after `FS_WRITE` returned.

0.2a1 hands large writes to the file system code in 32 KB pieces, which fits with writes of other sizes being damaged
with it too. A result "correct" means that run passed, not that the write size is safe.

**Later the same day (2026-11-30):**

* **Disk write size on the first drive** (test build, real PC, each 32 KB block sent to the disk in smaller pieces):
  with pieces of 2 KB (4 files) and 4 KB (12 files) nothing was damaged; with 6 KB, 8 KB, 12 KB, 16 KB, 24 + 8 KB and
  32 KB all files were damaged. Copying the data into a separate, physically contiguous buffer first did not help.
* **The first drive then began refusing all writes:** OS/2 reports it write-protected (SYS0019), and Windows shows the
  disk as read-only and the volume as needing repair. Windows reads the same wrong data that ArcaOS did. The drive **may
  be faulty**; this is not proven. (An original 2.9 MB file written to it by Windows was intact.)
* **A second drive** (another make, same exFAT layout) on the same PC, with 0.2a1: **no damage in 330 files of 3 MB**
  (about 1 GB), written one at a time in 32 KB, 64 KB, 4 KB and 4 MB pieces: 40 files of one test pattern in four
  rounds through a USB-C adapter, then 290 files from seven different sources on the USB port the first drive had used.
  The longer test was cut short by the system halt above. 0.1a1 and 0.1a3 were not tried with this drive.

**The cause is not proven.** What is known points to the first drive, but this driver and the OS/2 USB disk software are
not ruled out: only two drives were tried, and no other file system was tried on the first one. The test build that
limited the write size is not part of any release.

**Do not use this driver for data you cannot lose, and compare files you write to USB drives with the originals.**

## 32-bit entry points

* The module now exports `FS32_ATTRIBUTE`, so the kernel does seeks and file I/O through 32-bit entry points with flat
  pointers and 64-bit offsets: `FS32_CHGFILEPTRL`, `FS32_READ`, `FS32_WRITE` (and the two cache entries, which answer
  "not supported"). All other entry points are the 16-bit ones as before.
* The 32-bit functions (`ifs32c.c`) do not reimplement the file system: they go down to the existing 16-bit `FS_READ`,
  `FS_WRITE` and `FS_CHGFILEPTRL` (`thunk32.asm`, `ifs32.c`). Each request has its own 16-bit transfer block with
  copies of the open file structures and 32 KB of data; larger requests are done in pieces. Only the bytes the 16-bit
  code changed are written back to the kernel's structures.
* `MY_PROBEBUF` accepts the transfer blocks (they are the driver's own memory).
* Large file support is always on (the 32-bit entries get 64-bit positions); `/largefiles` is accepted and changes
  nothing. **The largest file is still 4 GB - 1** (the limits of 0.1a3 in the 16-bit code are unchanged).
* New test programs (built with `test\compile_io32.cmd`): `test\io32test.c` (writes and reads of many sizes, seeks,
  buffers above 512 MB, four threads) and `test\wfile.c` (one operation per run: `DosCopy`, set size, replace,
  delete).

## Tested

First the 32-bit entry points, before the Windows-file fix: ArcaOS 5.1.2 in VirtualBox, one virtual processor, the virtual SATA disk described above (about 1.9 GB): all six steps
of `io32test`, before and after a reboot; 3 MB files written in 32 KB (6 times), 64 KB (twice) and 4 KB pieces and
compared byte for byte; two such files compared again after a reboot; a program started from the exFAT drive.

Windows-file tests with the fix (same volume, restored before each group; after each group the data were flushed, the
machine powered off and the disk image checked from Windows with a script based on `test\exfat_verify.py`, extended to
count lost clusters): delete; shorten; overwrite; `DosCopy` of the Windows file and of a chained file to new names (one
longer than the source's) and of a small file onto the Windows file; shorten to 0 and write 3 MB; append and shorten
back. Contents were compared by MD5 where there was something to compare. In every group the number of lost clusters
stayed at the 60 the volume started with, no cluster in use was marked free, and no name checksum was wrong.

Repeated on the final code (with the fix): 3 MB files written in 32 KB (6 times), 64 KB (twice) and 4 KB pieces and
compared byte for byte, and a program run from the exFAT drive; then, from the restored volume, steps 1 to 5 of
`io32test`, a reboot (`SETBM /B`), two files written before it compared byte for byte, and all six steps of `io32test`.
All content checks passed.

A volume that was not shut down cleanly stays flagged dirty, and the driver then refuses to open its files and
directories (SYS0627). Seen here after `SETBM /f` followed by switching the virtual machine off. Repairing such a
volume with this driver's `CHKDSK` was not tested.

Not tested in these runs: files over 4 GB, several processors, real hardware (see the USB test above), `CHKDSK` and
Windows `chkdsk` on this build, removing a directory that Windows made larger than one cluster.

# Investigated after 0.1a3 (2026-11-24, not released)

Can the 16-bit driver seek past 4 GB by adding 32-bit entry points? Tried in a scratch copy, ArcaOS kernel 14.204 SMP, VM only.

* Exporting `FS32_ATTRIBUTE` (same value as `FS_ATTRIBUTE`) makes the kernel use the 32-bit entry points. `DosSetFilePtrL` then reaches `FS32_CHGFILEPTRL` with a 64-bit offset and flat pointers; a native 32-bit routine that updates `sfi_position`, `sfi_positionl` (open-file structure offsets 22 and 50) works.
* But the kernel then also calls `FS32_READ` / `FS32_WRITE` for all file I/O. With those not exported it jumps to address 0 (trap 000e in module LSWITCH, EIP 0168:00000000).
* So the 32-bit interface is all-or-nothing. It needs `FS32_READ` / `FS32_WRITE` (probably also `FS32_READFILEATCACHE` / `FS32_RETURNFILECACHE`) as 32-to-16 thunks (`KernThunkStackTo16`, flat pointers mapped to selectors with `DevHlp LinToGDTSelector`), or a native 32-bit core. Arca Noae's FAT32 (the same code base) stops at stubs that return "not supported" and leaves `FS32_ATTRIBUTE` commented out.
* Decision: not done. Files stay limited to 2 GB - 1 (4 GB - 1 with `/largefiles`).

# Release 0.1a3 (2026-11-24)

File size limits made safe and correct (found by the first large-file tests), plus test programs. Tested in an ArcaOS 5.1.2 virtual
machine (kernel 14.204 SMP) with exFAT partitions of 20 GB and 57 GB on a USB stick. Not tested on real hardware.

* **A 16-bit file system driver cannot seek past 4 GB on this kernel.** With `/largefiles`, 0.1a2 let an exFAT file grow past 4 GB, but a seek
  into such a file went to the wrong place. The driver trace (`test\fslog.c`) shows why: `DosSetFilePtrL` reaches the driver through the old
  32-bit `FS_CHGFILEPTR`, never through `FS_CHGFILEPTRL`, and the kernel passes only 32 bits of the offset (2 GB - 4 GB arrive as an unsigned number,
  4 GB and above lose their top bits; `DosSetFileSizeL` does arrive as `FS_NEWSIZEL` with 64 bits). The same test (`test\bigtest.c`) passes on JFS,
  a 32-bit driver, on the same system, so the kernel and the test are fine. Setting the large-file attribute earlier (at load time, not in
  `FS_INIT`) changed nothing. Going beyond 4 GB would need a 32-bit file system driver (the kernel's 32-bit interface passes 64-bit offsets); that is not done.
* **New limit: 2 GB - 1 by default, 4 GB - 1 with `/largefiles`, for exFAT too** (`MAXFILESIZE` in `src\ifs\ifsfile.c`). `FS_NEWSIZEL`, `FS_WRITE` and the initial allocation of
  `FS_OPENCREATE` refuse to go past it (error 87); the upstream FAT32 code exempted exFAT from the 4 GB test. Test `test\captest.c`: writes stop at 4,294,963,903 bytes.
* **Seeks between 2 GB and 4 GB work.** `FS_CHGFILEPTR` (the entry point the kernel uses) took the 32-bit offset as signed, so an absolute seek to 2 GB - 4 GB failed with
  "negative seek" (error 131). With `/largefiles` an absolute offset is now read as unsigned. `FS_CHGFILEPTRL` stored the new position cut to 32 bits (`(ULONG)llNewOffset`, a FAT32 leftover);
  it now keeps 64 bits, and the 32-bit copies of the file size and position in the open-file structure are clamped to 4 GB - 1 instead of wrapping around (a 5 GB file looked 947,912,704 bytes long).
  Result (3,500 MB file): seeks from the start, from the end and relative, and markers across 2 GB read back correctly; a 5,000 MB file is refused. Regression: the nine save patterns,
  growth of a driver-made file, free space before and after, and CHKDSK were unchanged and clean.
* Test programs added: `test\bigtest.c` (sizes, seeks and markers for big files), `test\captest.c` (the cap), `test\fslog.c` (switch the IFS trace on and read it; the safe way to call the private `DosFSCtl` functions),
  `test\bsec.c` (read a drive's boot sector or MBR), `test\psk.c` (list and kill processes by name or number on the test VM).
* Found, documented, not fixed: **a disk without a partition table is not offered to the driver** by the ArcaOS USB stack (the volume stays "unknown"; no `FS_MOUNT` call arrives). Windows Explorer formats
  such a stick without creating a partition table; `diskpart` with `create partition primary` does. A FAT32 (type 0C) partition on the same stick was not mapped either (not investigated).
  **`CHKDSK` (`exfatchk`) can report 0 free clusters** on a volume whose FAT holds a pre-filled chain for free clusters (a 57 GB stick formatted by another device); it trusts the FAT over the allocation bitmap. The driver counts from the bitmap and is not affected.
  `FORMAT` prints "The new type of file system is FAT32" for an exFAT volume (message text only).
* Not changed: the large-file default stays off. `DosSetFileSizeL` does not clear the added area (OS/2 does not promise zeros), as before.

# Release 0.1a2 (2026-11-24)

Two fixes (below) and test programs.
Tested in the ArcaOS 5.1.2 virtual machine with the same exFAT USB stick as 0.1a1. Not tested on real hardware.


* **Data loss fixed: growing a file that Windows wrote (found by the release test, 2026-11-24).** Windows stores an exFAT file contiguously and sets the
  NoFatChain flag, so the file has no chain in the FAT. When such a file had to grow, `NewSize` (`src\ifs\ifsfile.c`) took the new clusters from anywhere on the volume and linked
  them through the FAT, which a contiguous file does not use. If the cluster after the file's last one was already in use, the write stopped short at the end of the
  last cluster and returned success: the data after it was lost (in the test, a 200 KB append to a 41-byte file made by Windows stopped at 32 KB, the cluster size).
  Now the FAT chain of the clusters the file already has is written and the flag cleared before the file is extended (the same conversion directories have had since 0.1a1);
  the directory entry is updated with the next size change. Possible cause of the "`AE.EXE` does not save" report on a file made by Windows. Test: `test\growtest.c`.
* **FS_FSCTL hardening (found by a test program, ArcaOS 5.1.2 VM, 2026-11-24).** Several private `DosFSCtl` function codes of the upstream FAT32 code read their
  parameter or data buffer without checking that the caller supplied one. `DosFSCtl(..., FAT32_GETLOGDATA = 0x8000, no parameter buffer)` dereferenced a null
  pointer at ring 0 (`TRAP 000d` in `FS_FSCTL`) and stopped the system; any program could do it. Added the missing length checks in `src\ifs\fat32a.c` for
  `FAT32_GETLOGDATA`, `FAT32_SETPARMS` (the size test was `>` instead of `<`), `FAT32_WIN2OS`, `FAT32_QUERYSHORTNAME` (it also used the volume before checking it
  was found), `FAT32_MOUNTED`, `FAT32_GETVOLLABEL`, `FAT32_GETALLOC` and `FAT32_SETVOLLABEL`. A call without the buffer now returns an error code.
  The Arca Noae `FAT32.IFS` has the same weakness (the test program stopped the VM through it too).
* Tests (`test\savetest.c`, `test\growtest.c`, `test\fsprobe.c`, run on an 8 GB exFAT USB stick written by Windows): nine editor save patterns (replace, truncate, set size, temp file
  and rename, EA, time stamps, write-through); growing a Windows-made (contiguous) file by 200 KB and 5 MB and truncating it back, verified byte for byte; the queries
  a removable-media monitor can make (file system name, label, allocation, DASD ioctls) give the same answers on exFAT and on a FAT32 stick.
  Final 0.1a2 binary: after the fix, an append of 5 MB to the Windows-made file and of 3 MB to a driver-made file, each truncated back, left the free space unchanged and CHKDSK clean
  (no lost clusters, no cross-links). CHKDSK on the stick before the fix had reported lost clusters (164 in 8 chains, left by the failed and truncated appends of earlier runs and by hard stops of the VM).
* Known cosmetic issue, not in the driver: the Arca Noae "Removable Media" XCenter widget (Rich Walsh, RemMedia.dll) shows `Error` for an `EXFAT` drive (`Fat32`
  for FAT32). With the same driver renamed `FATEX` it shows `Unknown`, so the label depends on the file system name; the driver answers all queries of the widget exactly as FAT32.IFS does.

# Release 0.1a1 (2026-11-23), first alpha

First release of the exFAT-only build of the netlabs FAT32.IFS (SVN revision 384). Tested in an ArcaOS 5.1.2 virtual machine and
with Windows 11 (see Tests). Not tested on real hardware. User guide: `EXFAT.md`.

Changes in the last step of this release:
* Version 0.1a1 (`_VER` in `src\makefile.mk`, vendor OS2World in the BLDLEVEL string).
* Messages: the `FAT32:` prefix of the IFS run-time messages and of the utility messages is now `EXFAT:`; the utilities print `EXFAT version`.
  The boot-sector tests that must still recognise FAT32 volumes were not touched.
* Added `LICENSE` (LGPL 2.1 with a note on the third-party parts and on the patents) and `doc\EXFAT.md` (user guide).

# Changes to FS-EXFAT since the upstream state (SVN revision 384 of https://svn.netlabs.org/repos/fat32/trunk)

Upstream: https://svn.netlabs.org/repos/fat32/trunk, SVN revision 384, the starting point of this tree.

## Clean-up for release 0.1a1
* Removed what the release does not use: `src\util`, `loop`, `f32chk`, `problem`, `test`, `lib`; the Win32 and IBM C/Set (`icc`) and Microsoft C (`msc`) build files; the upstream `build*`, `_wcc`, `svnrev`, `envwic` scripts (replaced by `compile_wat.cmd`); `src\ufat32\win32.c`, `sys.cmd`; the documentation of removed parts (`build.txt`, `partfilt.*`, `fat32.kor`, `addenda`, `os2fat32.txt`, `problems.txt`, `deamon.txt`). The root makefile and the build directory list only name what is left. Everything is still in the upstream repository (SVN revision 384).

## Build (no source change)
* Added `compile_wat.cmd` (root), `.gitignore`. It builds `src\include`, `src\ifs\libc`, `src\ifs` and
  `src\ufat32` with `wmake -f makefile.wcc targets`, using the upstream makefiles with the environment of
  `buildw.cmd` (without the SVN query: `SVNREV=384`). `OS=owbuild` skips the upstream `lxlite` and `awk` steps.
* Removed `src\lib\dhcalls.lib` and `src\lib\fshelper.lib` (IBM DDK libraries, not used by the Open Watcom build;
  the IFS imports the FSHELPER entry points by ordinal in `src\ifs\makefile.wcc`).

## EXFATONLY (an exFAT-only driver, `-dEXFATONLY` in the makefiles)
* `src\ifs\makefile.wcc`: output `exfat.ifs` (was `fat32.ifs`), description text, `DOSBEEP` import (for `/aa`).
* `src\ifs\fat32a.c`: `FS_NAME` = `EXFAT`; new boot messages and switches `/v`, `/q`, `/w`, `/aa`;
  exFAT enabled by default; FAT12/16/32 mount masks cleared; `InitMessage` honours `/q`;
  messages prefixed `EXFAT: `.
* `src\ifs\ifsmount.c` (`FS_MOUNT`): any volume that is not exFAT is refused with `ERROR_VOLUME_NOT_MOUNTED`.
* `src\ifs\ifsachk.c`: shared memory name `\SHAREMEM\EXFAT\TRANSTBL`.
* `src\ufat32\makefile.wcc`: the real utility DLL is `uexfat.dll` (was `uunifat.dll`), the forwarder DLLs
  `ufat12/16/32.dll` and the old `uexfat.dll` forwarder are not built, the stand-alone tools are
  `exfatfmt.exe`, `exfatchk.exe`, `exfatsys.exe` (were `fat32fmt/chk/sys.exe`).
* `src\ufat32\os2.c`: `FS_NAME` = `EXFAT`; the volume label calls use `FS_NAME` instead of the literal `"FAT32"`.
* `src\ufat32\format.c`: exFAT is the default file system type.

## Header audit (see HEADER-AUDIT.md)
* Removed `src\ifsinf`, `src\lib\save`, `src\partfilt` (IBM/Microsoft notices; unbuilt) and `src\include\dhcalls.h`,
  `iorb.h`, `reqpkt.h` (IBM DDK origin; not used by the exFAT-only build). Clean rebuild verified.

## Clean-room headers (see PROVENANCE.md)
* New `src\include\fsd.h`, `fsh.h`, `devhelp.h`, `strat2.h`, `fsproto.h` and `src\ifs\dhwrap.asm` replace the IBM DDK-derived headers.
* `src\ifs\ifsmount.c`: no device-chain walk (kernel-provided capability pointers), no `devhdr.h`/`devcmd.h`/`sas.h`.
* `src\ifs\makefile.wcc`: `dhwrap.obj` added. `src\ifs\ifsswap.c`: one cast.

## Tests (ArcaOS 5.1.2 VM, 2026-11-23; scripts in `test\`)
* `IFS=C:\EXFAT\EXFAT.IFS /v /w /aa` loads next to the stripped FAT32.IFS (boot messages, wait for a key, beep).
* Blank 512 MB disk made an LVM compatibility volume (E:); `exfatfmt E: /FS:EXFAT` formats it; OS/2 `CHKDSK E:` reports "The type of file system for the disk is EXFAT" and loads `UEXFAT.DLL`.
* `test\exfattest1.cmd`: directories, long names with spaces, copy, rename, delete: MD5 sums identical.
* `test\exfattest2.cmd`: 76 MB and 12 MB files (MD5 identical), 900 files with long names in one directory, `CHKDSK`: no errors, 0% fragmented.
* **Windows interoperability** (the VDI was converted to a VHD, attached in Windows 11 with Disk Management, then converted back):
  * Windows mounted the volume our driver formatted, listed the files, all MD5 sums matched, `chkdsk` was clean.
  * A host-side script (`test\exfat_verify.py`) found no problems: boot region checksum, up-case table checksum, entry set checksums, name hashes, allocation bitmap equal to the clusters in use.
  * Windows added `$RECYCLE.BIN` and `System Volume Information` (directories with the NoFatChain flag set) and a few files; back on OS/2 the driver lists them and reads the files with MD5 sums equal to the ones read on the host (`exfattest3-5.cmd`).
* **Directory growth fixed.** `exfattest6.cmd` showed that a Windows-created (NoFatChain) directory could not grow beyond its first cluster. Fix in `src\ifs\fat32b.c`: `FindDirCluster` remembers the absolute path of the directories it resolves; when `ModifyDirectory` must add a cluster to an exFAT directory it converts a NoFatChain directory to a FAT chain, and afterwards `GrowDirParentUpdate` rewrites the directory's entry in its parent (length += cluster size, NoFatChain cleared). The length is now also updated for directories that were already chained.
* **Clean verification of the fix** (`test\exfatround1.cmd`, `exfatround3.cmd`): freshly formatted volume; Windows 11 created `winfolder` (contiguous), `café.txt` and a long-named file; OS/2 wrote 40 files into `winfolder` (MD5 identical); host check `exfat_verify.py`: no problems (boot/up-case/entry-set checksums, name hashes, directory lengths equal to their clusters, allocation bitmap exact); Windows `chkdsk` (read-only): "The file system was examined without finding problems", 49 files, 10 indexes.
* **Directory corruption fixed (found by the release check).** When an entry was added to a directory block that had free (deleted) entries, `CompactDir1` slid the entries of the block down. An entry set (a file or directory with its name entries) that started in that block and continued in the next one was split: Windows-made long names do this. In the release test the new directory `E:\final` landed in the middle of the Windows file `Text File Made in Windows 10 with long name.txt` and corrupted it. Fix: new `TailSetOffset1` in `src\ifs\fat32a.c`; `ModifyDirectory` (insert, exFAT) no longer rearranges the entry set at the end of a block that continues into the next block. Test `test\exfattest7.cmd` (fresh format; 50 files with names of different lengths, 25 deleted, 30 files and 10 directories added, 10 deleted, 10 added): 55 entry sets, 14 straddling a block boundary, 7 straddling a cluster, all intact; `exfat_verify.py` finds no problems.
* **Delete leaving orphan name entries fixed.** Windows `chkdsk` reported damage in the root directory after files had been deleted: the delete code of `ModifyDirectory` (exFAT) stopped one entry early, so the last name entry of a deleted set stayed in use. Fix: `>=` instead of `>` in the end-of-block test (DELETE and UPDATE branches, `src\ifs\fat32b.c`). `exfat_verify.py` now also reports orphan secondary entries. After the fix `exfattest7.cmd` gives: checker no problems, Windows `chkdsk` (read-only) "examined without finding problems".
* Leftovers of the failed attempt before the fix (a dangling entry-set primary, leaked clusters) show that an insert that fails halfway leaves garbage (upstream behaviour, not changed).
* Not tested: a volume written by Linux, real hardware, files over 2 GB, swap files.
