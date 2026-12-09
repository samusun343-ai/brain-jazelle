#!/bin/sh
# JzCvCheck v1 ビルド手順 (確立済みチェーン: clang-19 -> ld.lld-19 -r -> pe-link47 -> blr_build)
# 実行場所: サンドボックス直下 (~/workspace/sandboxes/brain-jazelle/)
# 出力先: build/jzcv/ (JzCvCheck.exe)
#
# 本体ソースは JzExtra と共有する (src/jzextra/probe_jzextra.c)。
# 差し替えるのは:
#   - ケース表: src/jzcv/jz_extra_cases.h (nop 2 回のみ)。
#     quoted include はソースファイルのあるディレクトリから解決
#     されるため、本スクリプトは共有ソースを build/jzcv/src/ へ
#     コピーし、ケース表も同じ場所へ置いてからコンパイルする。
#   - ファイル名 (jzcv_summary.txt 等) とバナー: -D で差し替え
#     (probe_jzextra.c 側に #ifndef ガードがある)。
set -e
SB="$(cd "$(dirname "$0")/../.." && pwd)"
if [ -d "$SB/toolchain/toolchain19/shims" ]; then PATH="$SB/toolchain/toolchain19/shims:$PATH"; export PATH; fi
mkdir -p "$SB/build/jzcv/src"
cp "$SB/src/jzextra/probe_jzextra.c" "$SB/build/jzcv/src/probe_jzcv.c"
cp "$SB/src/jzcv/jz_extra_cases.h" "$SB/build/jzcv/src/jz_extra_cases.h"
cp "$SB/src/jzcv/wincedef.h" "$SB/build/jzcv/src/wincedef.h"
python3 "$SB/src/common/jz_table_gen.py" > "$SB/src/jzcv/jz_stubs_gen.s"
CFLAGS="-target armv5te-none-eabi -marm -fshort-wchar -ffreestanding -fno-stack-protector -O2"
clang-19 $CFLAGS \
  -DX_SUMMARY_NAME='"jzcv_summary.txt"' \
  -DX_RESULT_NAME='"jzcv_result.txt"' \
  -DX_DETAIL_NAME='"jzcv_detail.txt"' \
  -DX_BANNER='"JzCvCheck v1"' \
  -DX_NOTE='"note: run1 is the first Jazelle entry of this launch. cv410=1 in its result line (or 260 in hits) means +0x410 Configuration Invalid was delivered on that entry."' \
  -c "$SB/build/jzcv/src/probe_jzcv.c" -o "$SB/build/jzcv/probe_jzcv_c.o"
clang-19 $CFLAGS -c "$SB/src/common/jz_sweep_asm.s" -o "$SB/build/jzcv/jz_sweep_asm.o"
clang-19 $CFLAGS -c "$SB/src/jzcv/jz_stubs_gen.s" -o "$SB/build/jzcv/jz_stubs_gen.o"
ld.lld-19 -r -o "$SB/build/jzcv/probe_jzcv.o" "$SB/build/jzcv/probe_jzcv_c.o" "$SB/build/jzcv/jz_sweep_asm.o" "$SB/build/jzcv/jz_stubs_gen.o"
python3 "$SB/toolchain/pe-link47.py" "$SB/build/jzcv/probe_jzcv.o" "$SB/build/jzcv/JzCvCheck.exe" --entry ce_entry
python3 "$SB/toolchain/blr_build.py" "$SB/build/jzcv/JzCvCheck.exe" "$SB/build/jzcv/JzCvCheck.blr"
