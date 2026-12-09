#!/bin/sh
# JzFF v2 ビルド手順 (確立済みチェーン: clang-19 -> ld.lld-19 -r -> pe-link47 -> blr_build)
# 実行場所: サンドボックス直下 (~/workspace/sandboxes/brain-jazelle/)
# 出力先: build/jzff2/
set -e
SB="$(cd "$(dirname "$0")/../.." && pwd)"
if [ -d "$SB/toolchain/toolchain19/shims" ]; then PATH="$SB/toolchain/toolchain19/shims:$PATH"; export PATH; fi
mkdir -p "$SB/build/jzff2"
python3 "$SB/src/common/jz_table_gen.py" > "$SB/src/jzff2/jz_stubs_gen.s"
cp "$SB/src/sweep23/jz_sweep_cases.h" "$SB/src/jzff2/jz_sweep_cases.h"
CFLAGS="-target armv5te-none-eabi -marm -fshort-wchar -ffreestanding -fno-stack-protector -O2"
clang-19 $CFLAGS -c "$SB/src/jzff2/probe_jzff.c"  -o "$SB/build/jzff2/probe_jzff_c.o"
clang-19 $CFLAGS -c "$SB/src/common/jz_sweep_asm.s" -o "$SB/build/jzff2/jz_sweep_asm.o"
clang-19 $CFLAGS -c "$SB/src/jzff2/jz_stubs_gen.s" -o "$SB/build/jzff2/jz_stubs_gen.o"
ld.lld-19 -r -o "$SB/build/jzff2/probe_jzff.o" "$SB/build/jzff2/probe_jzff_c.o" "$SB/build/jzff2/jz_sweep_asm.o" "$SB/build/jzff2/jz_stubs_gen.o"
python3 "$SB/toolchain/pe-link47.py" "$SB/build/jzff2/probe_jzff.o" "$SB/build/jzff2/AppMain.exe" --entry ce_entry
python3 "$SB/toolchain/blr_build.py" "$SB/build/jzff2/AppMain.exe" "$SB/build/jzff2/AppMain.blr"
