#!/bin/sh
# JzAll2 ビルド手順 (確立済みチェーン: clang-19 -> ld.lld-19 -r -> pe-link47 -> blr_build)
# 実行場所: サンドボックス直下 (~/workspace/sandboxes/brain-jazelle/)
# 出力先: build/jzall2/
set -e
SB="$(cd "$(dirname "$0")/../.." && pwd)"
if [ -d "$SB/toolchain/toolchain19/shims" ]; then PATH="$SB/toolchain/toolchain19/shims:$PATH"; export PATH; fi
mkdir -p "$SB/build/jzall2"
python3 "$SB/src/common/jz_table_gen.py" > "$SB/src/jzall2/jz_stubs_gen.s"
python3 "$SB/src/jzall2/jz_sweep_gen.py" > "$SB/src/jzall2/jz_sweep_cases.h"
CFLAGS="-target armv5te-none-eabi -marm -fshort-wchar -ffreestanding -fno-stack-protector -O2 -Wall -Wextra"
clang-19 $CFLAGS -c "$SB/src/jzall2/probe_jzall2.c"  -o "$SB/build/jzall2/probe_jzall2_c.o"
clang-19 $CFLAGS -c "$SB/src/jzall2/jz_all_asm.s" -o "$SB/build/jzall2/jz_all_asm.o"
clang-19 $CFLAGS -c "$SB/src/jzall2/jz_stubs_gen.s" -o "$SB/build/jzall2/jz_stubs_gen.o"
ld.lld-19 -r -o "$SB/build/jzall2/probe_jzall2.o" "$SB/build/jzall2/probe_jzall2_c.o" "$SB/build/jzall2/jz_all_asm.o" "$SB/build/jzall2/jz_stubs_gen.o"
python3 "$SB/toolchain/pe-link47.py" "$SB/build/jzall2/probe_jzall2.o" "$SB/build/jzall2/AppMain.exe" --entry ce_entry
python3 "$SB/toolchain/blr_build.py" "$SB/build/jzall2/AppMain.exe" "$SB/build/jzall2/AppMain.blr"
