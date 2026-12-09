#!/bin/sh
# JzProbe E4a v2 ビルド手順 (確立済みチェーン: clang-19 -> ld.lld-19 -r -> pe-link47 -> blr_build)
# 実行場所: サンドボックス直下 (~/workspace/sandboxes/brain-jazelle/)
# 出力先: build/e4av2/
set -e
SB="$(cd "$(dirname "$0")/../.." && pwd)"
if [ -d "$SB/toolchain/toolchain19/shims" ]; then PATH="$SB/toolchain/toolchain19/shims:$PATH"; export PATH; fi
mkdir -p "$SB/build/e4av2"
python3 "$SB/src/common/jz_table_gen.py" > "$SB/src/e4av2/jz_stubs_gen.s"
CFLAGS="-target armv5te-none-eabi -marm -fshort-wchar -ffreestanding -fno-stack-protector -O2"
clang-19 $CFLAGS -c "$SB/src/e4av2/probe_e4a.c"    -o "$SB/build/e4av2/probe_e4a_c.o"
clang-19 $CFLAGS -c "$SB/src/e4av2/jz_e4a_asm.s"   -o "$SB/build/e4av2/jz_e4a_asm.o"
clang-19 $CFLAGS -c "$SB/src/e4av2/jz_stubs_gen.s" -o "$SB/build/e4av2/jz_stubs_gen.o"
ld.lld-19 -r -o "$SB/build/e4av2/probe_e4a.o" "$SB/build/e4av2/probe_e4a_c.o" "$SB/build/e4av2/jz_e4a_asm.o" "$SB/build/e4av2/jz_stubs_gen.o"
python3 "$SB/toolchain/pe-link47.py" "$SB/build/e4av2/probe_e4a.o" "$SB/build/e4av2/AppMain.exe" --entry ce_entry
python3 "$SB/toolchain/blr_build.py" "$SB/build/e4av2/AppMain.exe" "$SB/build/e4av2/AppMain.blr"
