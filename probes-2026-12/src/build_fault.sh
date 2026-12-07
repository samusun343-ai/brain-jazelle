#!/bin/sh
# BerFault ビルド手順 (確立済みチェーン: clang-19 -> ld.lld-19 -r -> pe-link47 -> blr_build)
# 実行場所: サンドボックス直下 (~/workspace/sandboxes/brain-jazelle/)
# 出力先: build/berfault/
set -e
SB="$(cd "$(dirname "$0")/.." && pwd)"
if [ -d "$SB/toolchain/toolchain19/shims" ]; then PATH="$SB/toolchain/toolchain19/shims:$PATH"; export PATH; fi
mkdir -p "$SB/build/berfault"
CFLAGS="-target armv5te-none-eabi -marm -fshort-wchar -ffreestanding -fno-stack-protector -O2"
clang-19 $CFLAGS -c "$SB/src/fault.c"     -o "$SB/build/berfault/fault_c.o"
clang-19 $CFLAGS -c "$SB/src/fault_asm.s" -o "$SB/build/berfault/fault_asm.o"
ld.lld-19 -r -o "$SB/build/berfault/fault.o" "$SB/build/berfault/fault_c.o" "$SB/build/berfault/fault_asm.o"
python3 "$SB/toolchain/pe-link47.py" "$SB/build/berfault/fault.o" "$SB/build/berfault/AppMain.exe" --entry ce_entry
python3 "$SB/toolchain/blr_build.py" "$SB/build/berfault/AppMain.exe" "$SB/build/berfault/AppMain.blr"
