#!/bin/sh
# JzSweep v2.2 ビルド手順 (確立済みチェーン: clang-19 -> ld.lld-19 -r -> pe-link47 -> blr_build)
# 実行場所: サンドボックス直下 (~/workspace/sandboxes/brain-jazelle/)
# 出力先: build/sweep22/
set -e
SB="$(cd "$(dirname "$0")/../.." && pwd)"
if [ -d "$SB/toolchain/toolchain19/shims" ]; then PATH="$SB/toolchain/toolchain19/shims:$PATH"; export PATH; fi
mkdir -p "$SB/build/sweep22"
python3 "$SB/src/sweep22/jz_table_gen.py" > "$SB/src/sweep22/jz_stubs_gen.s"
python3 "$SB/src/sweep22/jz_sweep_gen.py" > "$SB/src/sweep22/jz_sweep_cases.h"
CFLAGS="-target armv5te-none-eabi -marm -fshort-wchar -ffreestanding -fno-stack-protector -O2"
clang-19 $CFLAGS -c "$SB/src/sweep22/probe_sweep22.c"  -o "$SB/build/sweep22/probe_sweep22_c.o"
clang-19 $CFLAGS -c "$SB/src/sweep22/jz_sweep_asm.s" -o "$SB/build/sweep22/jz_sweep_asm.o"
clang-19 $CFLAGS -c "$SB/src/sweep22/jz_stubs_gen.s" -o "$SB/build/sweep22/jz_stubs_gen.o"
ld.lld-19 -r -o "$SB/build/sweep22/probe_sweep22.o" "$SB/build/sweep22/probe_sweep22_c.o" "$SB/build/sweep22/jz_sweep_asm.o" "$SB/build/sweep22/jz_stubs_gen.o"
python3 "$SB/toolchain/pe-link47.py" "$SB/build/sweep22/probe_sweep22.o" "$SB/build/sweep22/AppMain.exe" --entry ce_entry
python3 "$SB/toolchain/blr_build.py" "$SB/build/sweep22/AppMain.exe" "$SB/build/sweep22/AppMain.blr"
