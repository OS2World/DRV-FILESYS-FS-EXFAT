@echo off
rem compile_io32.cmd - build io32test.exe and wfile.exe (GCC 9 for OS/2); run from the test directory; log: compile_io32.log
set UNIXROOT=C:
set PATH=C:\usr\bin;%PATH%
set C_INCLUDE_PATH=C:/usr/include
set LIBRARY_PATH=C:/usr/lib
set EMXOMFLD_TYPE=WLINK
set EMXOMFLD_LINKER=wl.exe
set EMXOMFLD_PRELINK=0
gcc -Zomf -Zmt -O1 -Wall -o io32test.exe io32test.c > compile_io32.log 2>&1
if errorlevel 1 goto failed
gcc -Zomf -O1 -Wall -o wfile.exe wfile.c >> compile_io32.log 2>&1
if errorlevel 1 goto failed
echo OK: io32test.exe wfile.exe
goto end
:failed
type compile_io32.log
echo FAILED
:end
