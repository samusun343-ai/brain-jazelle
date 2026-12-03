#!/bin/bash
# Build DCP probe #3 (route A: LockPages variants; route B: DCP
# SHA-256 job from OCRAM) with the established chain (same as
# build_probe_dcp2.sh):
#   clang-19 -> ld.lld-19 -r -> pe-link47.py --entry ce_entry
#   AppMain.blr via work-jazelle/tools/blr_build.py (prints verify:)
# Package: pkg3/アプリ/DcpProbe3/{AppMain.exe, AppMain.blr, index.din}
#          + README-dcpprobe3.txt, zipped to dcpprobe3.zip.
set -e
cd "$(dirname "$0")"
JZ=~/workspace/sandboxes/javazele/work-jazelle
TC=$JZ/tools/toolchain19/usr/lib/llvm-19/bin
export LD_LIBRARY_PATH=$JZ/tools/toolchain19/usr/lib/llvm-19/lib:$JZ/tools/toolchain19/usr/lib/x86_64-linux-gnu
CLANG=$TC/clang-19; LLD=$TC/ld.lld
CFLAGS="-target arm-none-eabi -march=armv5te -mfloat-abi=soft -ffreestanding -fshort-wchar -O1 -g0"
mkdir -p out

$CLANG $CFLAGS -c probe_dcp3.c -o out/probe_dcp3.o
$LLD -r out/probe_dcp3.o -o out/probe_dcp3_combined.o
python3 $JZ/tools/pe-link47.py out/probe_dcp3_combined.o out/dcpprobe3.exe --entry ce_entry
ls -lh out/dcpprobe3.exe
python3 -c "import json;d=json.load(open('out/dcpprobe3.exe.imports.json'));print('imports:',d)"

PKG=pkg3
APP=$PKG/アプリ/DcpProbe3
rm -rf "$PKG"
mkdir -p "$APP"
cp out/dcpprobe3.exe "$APP/AppMain.exe"
python3 $JZ/tools/blr_build.py "$APP/AppMain.exe" "$APP/AppMain.blr"
: > "$APP/index.din"
cp README-dcpprobe3.txt "$PKG/README-dcpprobe3.txt"

python3 - << 'EOF'
import zipfile, os, hashlib
out = 'dcpprobe3.zip'
if os.path.exists(out): os.remove(out)
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for root, dirs, files in os.walk('pkg3'):
        for f in sorted(files):
            p = os.path.join(root, f)
            z.write(p, os.path.relpath(p, 'pkg3'))
data = open(out, 'rb').read()
print('zip:', len(data), 'bytes, sha256:', hashlib.sha256(data).hexdigest())
print(zipfile.ZipFile(out).namelist())
EOF
sha256sum out/dcpprobe3.exe
find "$PKG" -type f | sort
