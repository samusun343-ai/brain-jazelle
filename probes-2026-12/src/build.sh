#!/bin/sh
# JzProbe E1/E3 v3 ビルド手順 (確立済みチェーン: clang-19 -> ld.lld-19 -r -> pe-link47 -> blr_build)
# 実行場所: サンドボックス直下 (~/workspace/sandboxes/brain-jazelle/)
# 出力先: build/v3/
set -e
SB="$(cd "$(dirname "$0")/.." && pwd)"
# clang-19 / ld.lld-19 はサンドボックス内 toolchain/toolchain19 (deb 展開) の shim を優先
if [ -d "$SB/toolchain/toolchain19/shims" ]; then PATH="$SB/toolchain/toolchain19/shims:$PATH"; export PATH; fi
mkdir -p "$SB/build/v3"
CFLAGS="-target armv5te-none-eabi -marm -fshort-wchar -ffreestanding -fno-stack-protector -O2"
clang-19 $CFLAGS -c "$SB/src/probe.c"  -o "$SB/build/v3/probe_c.o"
clang-19 $CFLAGS -c "$SB/src/jz_asm.s" -o "$SB/build/v3/jz_asm.o"
ld.lld-19 -r -o "$SB/build/v3/probe.o" "$SB/build/v3/probe_c.o" "$SB/build/v3/jz_asm.o"
python3 "$SB/toolchain/pe-link47.py" "$SB/build/v3/probe.o" "$SB/build/v3/AppMain.exe" --entry ce_entry
python3 "$SB/toolchain/blr_build.py" "$SB/build/v3/AppMain.exe" "$SB/build/v3/AppMain.blr"
