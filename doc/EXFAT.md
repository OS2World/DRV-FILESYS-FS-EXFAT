# EXFAT.IFS 0.2a1 - user guide

EXFAT.IFS lets OS/2 and ArcaOS use exFAT volumes (SDXC cards, USB sticks and external disks formatted as exFAT,
files up to 4 GB - 1; see Limits). It mounts **only exFAT**. FAT12/FAT16/FAT32 volumes are left to the normal FAT32.IFS, and the two
drivers can be installed together.

> **Alpha, with known bugs.** Tested in a VirtualBox virtual machine (ArcaOS 5.1.2) and by exchanging disks with
> Windows 11. **On real hardware only USB write tests were run. Not tested with Linux, or as a swap or boot volume.**
> Keep a copy of `CONFIG.SYS` and a way to edit it at boot. **Do not use it on data you cannot lose, or on a PC that
> must not stop.**
>
> * **Files destroyed.** While one program wrote files and others listed the folder and read them, including the one
>   being written, 4 of 33 files that the writer saved without an error were wrong or empty (0.2a1, virtual machine).
>   **Until this is fixed, do not open a file that is still being copied or saved.**
> * **System halt.** On a real PC the driver stopped the whole system (`EXFAT: No Oldest entry found!`, its disk
>   cache) during a long write test with 0.2a1. The cause is unknown; the cache code is the same in the earlier releases.
> * **USB: wrong data saved.** Writing to one USB drive saved wrong data and reported success, on a real PC (0.1a1 and
>   0.2a1) and in a virtual machine (0.1a3 and 0.2a1). That drive later refused all writes and may be faulty (not
>   proven). A second drive got 330 test files right with 0.2a1. Compare what you write with the originals.
> * **Folder updates are not locked (open in 0.2a1).** When two changes to a folder happen at once, finished files can be
>   left empty or disappear, and disk space is lost. One writing program is enough if others read its files. (An earlier
>   version of this text said that only disk space was lost.)
> * Releases before 0.2a1 also have the code behind the Windows-file bugs fixed in 0.2a1 (lost space after delete,
>   shorten or overwrite of such files; broken copies with `DosCopy`); they were not tested on those releases.
>
> Details: `CHANGES.md`.

> **Legal note.** exFAT is a Microsoft file system and is covered by Microsoft patents. This is why Arca Noae ships
> FAT32.IFS without exFAT. The source code is LGPL, which does not give a patent licence. You are responsible for
> checking whether you may use or distribute this driver.

## Files

| File | What it is |
|---|---|
| `EXFAT.IFS` | the installable file system driver |
| `UEXFAT.DLL` | used by the OS/2 `FORMAT` and `CHKDSK` commands (file system name EXFAT) |
| `EXFATFMT.EXE`, `EXFATCHK.EXE`, `EXFATSYS.EXE` | stand-alone format, check and system tools |

## Install

1. Back up `CONFIG.SYS`. A bad file system driver can stop the boot, so know how to edit it at boot (for example Alt+F1).
2. Copy `EXFAT.IFS` to a directory of your choice, for example `C:\OS2\BOOT`.
3. Copy `UEXFAT.DLL` to a directory in your `LIBPATH`, for example `C:\OS2\DLL`.
4. Add a line to `CONFIG.SYS`, after the FAT32.IFS line if there is one:
   `IFS=C:\OS2\BOOT\EXFAT.IFS /cache:2048 /h`
   (the cache size is in KB; without `/cache:` the default is 1024 KB. Use `/v` to see the version at boot.)
5. Reboot.

A partition or disk must get a drive letter before the driver can use it: LVM (the Logical Volume Manager) assigns
letters to partitions of type 07 ("HPFS/NTFS/exFAT") as compatibility volumes. Removable media (USB sticks, cards in a
USB reader) get a letter from the USB drivers.

## Use

* **Format** a volume as exFAT: `EXFATFMT.EXE X: /FS:EXFAT /V:label` (tested). `FORMAT X: /FS:EXFAT` should work too, because the OS/2 `FORMAT` loads `UEXFAT.DLL` for the file system name EXFAT as `CHKDSK` does, but it has not been tried. Formatting erases the volume.
* **Check** a volume: `CHKDSK X:` (it reports the file system type EXFAT and loads `UEXFAT.DLL`); `/F` is meant to fix errors (not tried).
* Everything else is the normal file system interface: copy, rename, delete, long names (Unicode), directories.

The standard `CHKDSK`/`FORMAT` messages come from the OS/2 message file `OSO001.MSG`. In a session whose `DPATH` is empty (for example a remote ssh session) the tools print "SYSxxxx (Message file not found!)"; with `DPATH` containing `C:\OS2\SYSTEM` they print the normal text (verified).

## Parameters

Boot messages follow the EDM2 "Suggestion for OS/2 and eComStation Drivers Arguments": quiet by default (only errors and
warnings), every line starts with `EXFAT: `, failures read `EXFAT: EXFAT.IFS could not be loaded. <reason>`.

| Parameter | Effect |
|---|---|
| `/v` | print the version and the settings in use |
| `/q` | no messages at all, not even errors |
| `/w` | wait for a key after the messages |
| `/aa` | beep when the driver loaded |
| `/exfat:<drives>` | mount only these drive letters, for example `/exfat:efg`; `/exfat:*` all (the default); `/exfat:-ab` all except A and B |
| `/cache:<KB>` | cache size, default 1024 |
| `/h` | put the cache in high memory |
| `/rasectors:<n>` | read-ahead sectors |
| `/eas`, `/eas2` | extended attribute handling (see `src\doc\fat32.txt`) |
| `/largefiles` | accepted, no effect: large file support is always on since 0.2a1 (see Limits) |
| `/monitor` | trace to the OS/2 trace buffer (diagnostics) |
| `/autocheck:<drives>` | check these drives at boot |

The full description of the shared options is in the upstream manual `src\doc\fat32.txt` (written for FAT32.IFS).

## Limits

* **File size: 4 GB - 1.** exFAT itself allows far bigger files. 0.2a1 has 32-bit entry points that receive 64-bit
  positions, but the file system code below them is not ready for files of 4 GB and more, so the driver refuses to create
  or grow one (error 87, "invalid parameter"). Do not use it with files of 4 GB or more that another system made.
* **A partition table is required.** A removable disk without one (the exFAT boot sector in sector 0) is not offered to the driver.
  Use Disk Management or `diskpart` (`create partition primary`) in Windows; Explorer's "Format" keeps a disk partition-less.

## What is different from FAT32.IFS

* It mounts only exFAT volumes, its file system name is `EXFAT`, and the utility DLL is `UEXFAT.DLL`.
* The FAT12/16/32 forwarder DLLs, the loop driver, the partition filter and the other upstream utilities are not included.
* The device-chain walk that fetched the disk driver's capabilities was replaced by the pointers the kernel passes to the
  file system at mount time.
* Directories that Windows made contiguous (flag "NoFatChain") are converted to a normal cluster chain when they must grow,
  and the length in the parent directory entry is kept up to date.
* Contiguous files made by Windows are freed by their length when they are deleted, shortened or replaced (0.2a1).

## Known issues

* Alpha: tested in a virtual machine, with Windows 11, and (USB writing only) on one real PC. Not tested with memory cards or readers, Linux, or as
  swap/boot volume. With 0.2a1, only files of a few MB were tested (0.1a3: up to 3.5 GB).
* The system halt, USB and parallel-write problems above.
* After a crash or power loss the volume is flagged dirty and the driver refuses to open its files and directories
  (SYS0627). Repair with this driver's `CHKDSK` was not tested.
* From reading the code, not tested: Windows can give a file more space than the data written to it. The driver works
  with the length of the written data, so changing such a file may lose the extra space.
* Removing a directory that Windows made larger than one cluster was fixed with the file bugs in 0.2a1 but not tested.
* An insert that fails halfway (for example disk full) can leave a dangling directory entry or unreleased clusters
  (upstream behaviour).
* Messages of `FORMAT` and `CHKDSK` come from the OS/2 message file and speak of the "FAT" file system in general.
* Extended attributes (`/eas`) were not tried.
* Creating, deleting and re-creating many files (entry sets of all lengths, across block boundaries) was tested and checked by Windows `chkdsk` (`test\exfattest7.cmd`). Renaming across block boundaries on its own was not; the directory code is the upstream code with the fixes listed in `CHANGES.md`, so expect more bugs of this kind in an alpha.

## Reporting problems

Say which OS/2 version, which device, the exact `CONFIG.SYS` line, and what `EXFAT: ...` messages appeared at boot.
Source and history: https://github.com/OS2World/DRV-FILESYS-FS-EXFAT
