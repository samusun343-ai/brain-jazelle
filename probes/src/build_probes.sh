#!/bin/bash
# Build the three Jazelle probes + the QEMU smoke-test launcher.
# Toolchain: SDK sandbox clang + pelink (same as work-avian build-probes.sh).
set -e
JZ=~/workspace/brain-analysis/work-jazelle
P=$JZ/probe
SB=~/workspace/wince-sdk-sandbox
LLVM=$SB/work/toolroot/usr/lib/llvm-18/bin
CFLAGS="-target arm-none-eabi -march=armv5te -mfloat-abi=soft -ffreestanding -fshort-wchar -O1 -g0"

cd "$P"
mkdir -p out

$LLVM/clang $CFLAGS -c jz_asm.s -o out/jz_asm.o

for name in a b c; do
  $LLVM/clang $CFLAGS -c probe_$name.c -o out/probe_$name.o
  python3 $SB/package/tools/pelink.py out/probe_$name.o out/jz_asm.o \
      --defdir $SB/out/def -o out/jzprobe_$name.exe --entry ce_entry
  echo "jzprobe_$name.exe built"
done

$LLVM/clang $CFLAGS -c launcher.c -o out/launcher.o
python3 $SB/package/tools/pelink.py out/launcher.o \
    --defdir $SB/out/def -o out/jz_launcher.exe --entry ce_entry
echo "jz_launcher.exe built"

ls -la out/*.exe
