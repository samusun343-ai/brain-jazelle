#!/bin/bash
# Build probe D (per-bytecode sweep) with the established chain:
# clang-19 -> ld.lld-19 -r -> tools/pe-link47.py -> blr via build script
# Toolchain: sandbox-local extraction in ../tools/toolchain19
# (Ubuntu clang-19/lld-19 .debs unpacked with dpkg-deb -x; the
# system clang in work-jvm/toolchain is a broken symlink husk).
set -e
cd "$(dirname "$0")"
JZ=~/workspace/sandboxes/javazele/work-jazelle
TC=$JZ/tools/toolchain19/usr/lib/llvm-19/bin
export LD_LIBRARY_PATH=$JZ/tools/toolchain19/usr/lib/llvm-19/lib:$JZ/tools/toolchain19/usr/lib/x86_64-linux-gnu
CLANG=$TC/clang-19; LLD=$TC/ld.lld
CFLAGS="-target arm-none-eabi -march=armv5te -mfloat-abi=soft -ffreestanding -fshort-wchar -O1 -g0"
mkdir -p out
python3 gen_tests.py > tests_d.h
$CLANG $CFLAGS -c probe_d.c -o out/probe_d.o
$CLANG $CFLAGS -c jz_sweep.s -o out/jz_sweep.o
$LLD -r out/probe_d.o out/jz_sweep.o -o out/probe_d_combined.o
python3 $JZ/tools/pe-link47.py out/probe_d_combined.o out/jzprobe_d.exe --entry ce_entry
ls -lh out/jzprobe_d.exe
