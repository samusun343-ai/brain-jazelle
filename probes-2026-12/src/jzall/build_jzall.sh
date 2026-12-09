#!/bin/sh
# JzAll v1 ビルド手順 (確立済みチェーン: clang-19 -> ld.lld-19 -r -> pe-link47 -> blr_build)
# 実行場所: サンドボックス直下 (~/workspace/sandboxes/brain-jazelle/)
# 出力先: build/jzall/
set -e
SB="$(cd "$(dirname "$0")/../.." && pwd)"
if [ -d "$SB/toolchain/toolchain19/shims" ]; then PATH="$SB/toolchain/toolchain19/shims:$PATH"; export PATH; fi
mkdir -p "$SB/build/jzall"
python3 "$SB/src/common/jz_table_gen.py" > "$SB/src/jzall/jz_stubs_gen.s"
python3 "$SB/src/jzall/jz_sweep_gen.py" > "$SB/src/jzall/jz_sweep_cases.h"
CFLAGS="-target armv5te-none-eabi -marm -fshort-wchar -ffreestanding -fno-stack-protector -O2 -Wall -Wextra"
clang-19 $CFLAGS -c "$SB/src/jzall/probe_jzall.c"  -o "$SB/build/jzall/probe_jzall_c.o"
clang-19 $CFLAGS -c "$SB/src/jzall/jz_all_asm.s" -o "$SB/build/jzall/jz_all_asm.o"
clang-19 $CFLAGS -c "$SB/src/jzall/jz_stubs_gen.s" -o "$SB/build/jzall/jz_stubs_gen.o"
ld.lld-19 -r -o "$SB/build/jzall/probe_jzall.o" "$SB/build/jzall/probe_jzall_c.o" "$SB/build/jzall/jz_all_asm.o" "$SB/build/jzall/jz_stubs_gen.o"
python3 "$SB/toolchain/pe-link47.py" "$SB/build/jzall/probe_jzall.o" "$SB/build/jzall/AppMain.exe" --entry ce_entry
python3 "$SB/toolchain/blr_build.py" "$SB/build/jzall/AppMain.exe" "$SB/build/jzall/AppMain.blr"
