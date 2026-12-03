#!/bin/bash
# Build PaHelper (Scalpel PA workflow: publish VA + pattern, take
# the PA from painput.txt, verify by pattern, run the DCP SHA-256
# job on a normal-RAM buffer) with the established chain (same as
# build_probe_dcp3.sh):
#   clang-19 -> ld.lld-19 -r -> pe-link47.py --entry ce_entry
#   AppMain.blr via work-jazelle/tools/blr_build.py (prints verify:)
# Package: pkg4/アプリ/PaHelper/{AppMain.exe, AppMain.blr, index.din}
#          + README-pahelper.txt, zipped to pahelper.zip.
set -e
cd "$(dirname "$0")"
JZ=~/workspace/sandboxes/javazele/work-jazelle
TC=$JZ/tools/toolchain19/usr/lib/llvm-19/bin
export LD_LIBRARY_PATH=$JZ/tools/toolchain19/usr/lib/llvm-19/lib:$JZ/tools/toolchain19/usr/lib/x86_64-linux-gnu
CLANG=$TC/clang-19; LLD=$TC/ld.lld
CFLAGS="-target arm-none-eabi -march=armv5te -mfloat-abi=soft -ffreestanding -fshort-wchar -O1 -g0"
mkdir -p out

$CLANG $CFLAGS -c pa_helper.c -o out/pa_helper.o
$LLD -r out/pa_helper.o -o out/pa_helper_combined.o
python3 $JZ/tools/pe-link47.py out/pa_helper_combined.o out/pahelper.exe --entry ce_entry
ls -lh out/pahelper.exe
python3 -c "import json;d=json.load(open('out/pahelper.exe.imports.json'));print('imports:',d)"

PKG=pkg4
APP=$PKG/アプリ/PaHelper
rm -rf "$PKG"
mkdir -p "$APP"
cp out/pahelper.exe "$APP/AppMain.exe"
python3 $JZ/tools/blr_build.py "$APP/AppMain.exe" "$APP/AppMain.blr"
: > "$APP/index.din"
cp README-pahelper.txt "$PKG/README-pahelper.txt"

python3 - << 'EOF'
import zipfile, os, hashlib
out = 'pahelper.zip'
if os.path.exists(out): os.remove(out)
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for root, dirs, files in os.walk('pkg4'):
        for f in sorted(files):
            p = os.path.join(root, f)
            z.write(p, os.path.relpath(p, 'pkg4'))
data = open(out, 'rb').read()
print('zip:', len(data), 'bytes, sha256:', hashlib.sha256(data).hexdigest())
print(zipfile.ZipFile(out).namelist())
EOF
sha256sum out/pahelper.exe
find "$PKG" -type f | sort
