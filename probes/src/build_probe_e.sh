#!/bin/bash
# Build probe E1 / E2 with the established chain (see
# build_probe_d2.sh): clang-19 -> ld.lld-19 -r -> pe-link47.py.
# AppMain.blr is generated separately with tools/blr_build.py.
set -e
cd "$(dirname "$0")"
JZ=~/workspace/sandboxes/javazele/work-jazelle
TC=$JZ/tools/toolchain19/usr/lib/llvm-19/bin
export LD_LIBRARY_PATH=$JZ/tools/toolchain19/usr/lib/llvm-19/lib:$JZ/tools/toolchain19/usr/lib/x86_64-linux-gnu
CLANG=$TC/clang-19; LLD=$TC/ld.lld
CFLAGS="-target arm-none-eabi -march=armv5te -mfloat-abi=soft -ffreestanding -fshort-wchar -O1 -g0"
mkdir -p out
python3 gen_tests_e.py
python3 make_e2_driver.py
for v in e1 e2; do
  $CLANG $CFLAGS -c probe_$v.c -o out/probe_$v.o
  $CLANG $CFLAGS -c jz_sweep_e.s -o out/jz_sweep_e_$v.o
  $LLD -r out/probe_$v.o out/jz_sweep_e_$v.o -o out/probe_${v}_combined.o
  python3 $JZ/tools/pe-link47.py out/probe_${v}_combined.o out/jzprobe_$v.exe --entry ce_entry
  ls -lh out/jzprobe_$v.exe
done
