#!/bin/bash
# Build probe U1 with the established chain (see build_probe_e.sh):
# clang-19 -> ld.lld-19 -r -> pe-link47.py.
# AppMain.blr is generated separately with tools/blr_build.py.
set -e
cd "$(dirname "$0")"
JZ=~/workspace/sandboxes/javazele/work-jazelle
TC=$JZ/tools/toolchain19/usr/lib/llvm-19/bin
export LD_LIBRARY_PATH=$JZ/tools/toolchain19/usr/lib/llvm-19/lib:$JZ/tools/toolchain19/usr/lib/x86_64-linux-gnu
CLANG=$TC/clang-19; LLD=$TC/ld.lld
CFLAGS="-target arm-none-eabi -march=armv5te -mfloat-abi=soft -ffreestanding -fshort-wchar -O1 -g0"
mkdir -p out
python3 gen_tests_u.py
$CLANG $CFLAGS -c probe_u1.c -o out/probe_u1.o
$CLANG $CFLAGS -c jz_sweep_e.s -o out/jz_sweep_e_u1.o
$LLD -r out/probe_u1.o out/jz_sweep_e_u1.o -o out/probe_u1_combined.o
python3 $JZ/tools/pe-link47.py out/probe_u1_combined.o out/jzprobe_u1.exe --entry ce_entry
ls -lh out/jzprobe_u1.exe
