#!/bin/sh
# JzProbe E1/E3 ビルド手順 (確立済みチェーン: clang-19 -> ld.lld-19 -r -> pe-link47 -> blr_build)
# 実行場所: サンドボックス直下 (~/workspace/sandboxes/brain-jazelle/)
set -e
SB="$(cd "$(dirname "$0")/.." && pwd)"
CFLAGS="-target armv5te-none-eabi -marm -fshort-wchar -ffreestanding -fno-stack-protector -O2"
clang-19 $CFLAGS -c "$SB/src/probe.c"  -o "$SB/build/probe_c.o"
clang-19 $CFLAGS -c "$SB/src/jz_asm.s" -o "$SB/build/jz_asm.o"
ld.lld-19 -r -o "$SB/build/probe.o" "$SB/build/probe_c.o" "$SB/build/jz_asm.o"
python3 "$SB/toolchain/pe-link47.py" "$SB/build/probe.o" "$SB/build/AppMain.exe" --entry ce_entry
python3 "$SB/toolchain/blr_build.py" "$SB/build/AppMain.exe" "$SB/build/AppMain.blr"
