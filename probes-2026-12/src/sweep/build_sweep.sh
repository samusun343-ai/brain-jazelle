#!/bin/sh
# JzSweep ビルド手順 (確立済みチェーン: clang-19 -> ld.lld-19 -r -> pe-link47 -> blr_build)
# 実行場所: サンドボックス直下 (~/workspace/sandboxes/brain-jazelle/)
# 出力先: build/sweep/
set -e
SB="$(cd "$(dirname "$0")/../.." && pwd)"
if [ -d "$SB/toolchain/toolchain19/shims" ]; then PATH="$SB/toolchain/toolchain19/shims:$PATH"; export PATH; fi
mkdir -p "$SB/build/sweep"
python3 "$SB/src/common/jz_table_gen.py" > "$SB/src/sweep/jz_stubs_gen.s"
python3 "$SB/src/sweep/jz_sweep_gen.py" > "$SB/src/sweep/jz_sweep_cases.h"
CFLAGS="-target armv5te-none-eabi -marm -fshort-wchar -ffreestanding -fno-stack-protector -O2"
clang-19 $CFLAGS -c "$SB/src/sweep/probe_sweep.c"  -o "$SB/build/sweep/probe_sweep_c.o"
clang-19 $CFLAGS -c "$SB/src/common/jz_sweep_asm.s" -o "$SB/build/sweep/jz_sweep_asm.o"
clang-19 $CFLAGS -c "$SB/src/sweep/jz_stubs_gen.s" -o "$SB/build/sweep/jz_stubs_gen.o"
ld.lld-19 -r -o "$SB/build/sweep/probe_sweep.o" "$SB/build/sweep/probe_sweep_c.o" "$SB/build/sweep/jz_sweep_asm.o" "$SB/build/sweep/jz_stubs_gen.o"
python3 "$SB/toolchain/pe-link47.py" "$SB/build/sweep/probe_sweep.o" "$SB/build/sweep/AppMain.exe" --entry ce_entry
python3 "$SB/toolchain/blr_build.py" "$SB/build/sweep/AppMain.exe" "$SB/build/sweep/AppMain.blr"
