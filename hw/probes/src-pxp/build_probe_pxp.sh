#!/bin/bash
# Build PXP probe #1 (read-only register dump) with the established
# chain (same as work-dcp/build_probe_dcp3.sh):
#   clang-19 -> ld.lld-19 -r -> pe-link47.py --entry ce_entry
#   AppMain.blr via work-jazelle/tools/blr_build.py (prints verify:)
# Package: pkg/アプリ/PxpProbe1/{AppMain.exe, AppMain.blr, index.din}
#          + README-pxpprobe1.txt, zipped to pxpprobe1.zip.
set -e
cd "$(dirname "$0")"
JZ=~/workspace/sandboxes/javazele/work-jazelle
TC=$JZ/tools/toolchain19/usr/lib/llvm-19/bin
export LD_LIBRARY_PATH=$JZ/tools/toolchain19/usr/lib/llvm-19/lib:$JZ/tools/toolchain19/usr/lib/x86_64-linux-gnu
CLANG=$TC/clang-19; LLD=$TC/ld.lld
CFLAGS="-target arm-none-eabi -march=armv5te -mfloat-abi=soft -ffreestanding -fshort-wchar -O1 -g0"
mkdir -p out

$CLANG $CFLAGS -c probe_pxp.c -o out/probe_pxp.o
$LLD -r out/probe_pxp.o -o out/probe_pxp_combined.o
python3 $JZ/tools/pe-link47.py out/probe_pxp_combined.o out/pxpprobe1.exe --entry ce_entry
ls -lh out/pxpprobe1.exe
python3 -c "import json;d=json.load(open('out/pxpprobe1.exe.imports.json'));print('imports:',d)"

PKG=pkg
APP=$PKG/アプリ/PxpProbe1
rm -rf "$PKG"
mkdir -p "$APP"
cp out/pxpprobe1.exe "$APP/AppMain.exe"
python3 $JZ/tools/blr_build.py "$APP/AppMain.exe" "$APP/AppMain.blr"
: > "$APP/index.din"
cp README-pxpprobe1.txt "$PKG/README-pxpprobe1.txt"

python3 - << 'EOF'
import zipfile, os, hashlib
out = 'pxpprobe1.zip'
if os.path.exists(out): os.remove(out)
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for root, dirs, files in os.walk('pkg'):
        for f in sorted(files):
            p = os.path.join(root, f)
            z.write(p, os.path.relpath(p, 'pkg'))
data = open(out, 'rb').read()
print('zip:', len(data), 'bytes, sha256:', hashlib.sha256(data).hexdigest())
print(zipfile.ZipFile(out).namelist())
EOF
sha256sum out/pxpprobe1.exe
find "$PKG" -type f | sort
