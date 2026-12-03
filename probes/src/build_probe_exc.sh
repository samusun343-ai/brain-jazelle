#!/bin/bash
# Build JzExcTest (campaign J-U stage 1) with the established chain:
# clang-19 -> pe-link47.py.  Pure C, no assembly file, and above all
# NO Jazelle/CP14 code: the only faults raised are a generic UDF
# instruction word and a NULL-pointer write in child processes.
set -e
cd "$(dirname "$0")"
JZ=~/workspace/sandboxes/javazele/work-jazelle
TC=$JZ/tools/toolchain19/usr/lib/llvm-19/bin
export LD_LIBRARY_PATH=$JZ/tools/toolchain19/usr/lib/llvm-19/lib:$JZ/tools/toolchain19/usr/lib/x86_64-linux-gnu
CLANG=$TC/clang-19
CFLAGS="-target arm-none-eabi -march=armv5te -mfloat-abi=soft -ffreestanding -fshort-wchar -O1 -g0"
mkdir -p out
$CLANG $CFLAGS -c probe_exc.c -o out/probe_exc.o
python3 $JZ/tools/pe-link47.py out/probe_exc.o out/jzexctest.exe --entry ce_entry
ls -lh out/jzexctest.exe

# Package: SD additional-app layout, same as pkg-u1.
PKG=$JZ/pkg-exc
rm -rf "$PKG"
mkdir -p "$PKG/アプリ/JzExcTest"
cp out/jzexctest.exe "$PKG/アプリ/JzExcTest/AppMain.exe"
python3 $JZ/tools/blr_build.py "$PKG/アプリ/JzExcTest/AppMain.exe" \
    "$PKG/アプリ/JzExcTest/AppMain.blr"
: > "$PKG/アプリ/JzExcTest/index.din"
cp JzExcTest-README.txt "$PKG/"
cd "$PKG" && zip -r "$JZ/jzexctest.zip" . > /dev/null
ls -lh "$JZ/jzexctest.zip"
find "$PKG" -type f | sort
