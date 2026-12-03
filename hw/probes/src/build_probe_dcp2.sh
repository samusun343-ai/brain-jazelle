#!/bin/bash
# Build DCP probe #2 (physical address + DCP SHA-256 job) with the
# established chain (same as build_probe_dcp.sh):
#   clang-19 -> ld.lld-19 -r -> pe-link47.py --entry ce_entry
#   AppMain.blr via work-jazelle/tools/blr_build.py (prints verify:)
# Package: pkg2/アプリ/DcpProbe2/{AppMain.exe, AppMain.blr, index.din}
#          + README-dcpprobe2.txt, zipped to dcpprobe2.zip.
set -e
cd "$(dirname "$0")"
JZ=~/workspace/sandboxes/javazele/work-jazelle
TC=$JZ/tools/toolchain19/usr/lib/llvm-19/bin
export LD_LIBRARY_PATH=$JZ/tools/toolchain19/usr/lib/llvm-19/lib:$JZ/tools/toolchain19/usr/lib/x86_64-linux-gnu
CLANG=$TC/clang-19; LLD=$TC/ld.lld
CFLAGS="-target arm-none-eabi -march=armv5te -mfloat-abi=soft -ffreestanding -fshort-wchar -O1 -g0"
mkdir -p out

$CLANG $CFLAGS -c probe_dcp2.c -o out/probe_dcp2.o
$LLD -r out/probe_dcp2.o -o out/probe_dcp2_combined.o
python3 $JZ/tools/pe-link47.py out/probe_dcp2_combined.o out/dcpprobe2.exe --entry ce_entry
ls -lh out/dcpprobe2.exe
python3 -c "import json;d=json.load(open('out/dcpprobe2.exe.imports.json'));print('imports:',d)"

PKG=pkg2
APP=$PKG/アプリ/DcpProbe2
rm -rf "$PKG"
mkdir -p "$APP"
cp out/dcpprobe2.exe "$APP/AppMain.exe"
python3 $JZ/tools/blr_build.py "$APP/AppMain.exe" "$APP/AppMain.blr"
: > "$APP/index.din"
cp README-dcpprobe2.txt "$PKG/README-dcpprobe2.txt"

python3 - << 'EOF'
import zipfile, os, hashlib
out = 'dcpprobe2.zip'
if os.path.exists(out): os.remove(out)
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for root, dirs, files in os.walk('pkg2'):
        for f in sorted(files):
            p = os.path.join(root, f)
            z.write(p, os.path.relpath(p, 'pkg2'))
data = open(out, 'rb').read()
print('zip:', len(data), 'bytes, sha256:', hashlib.sha256(data).hexdigest())
print(zipfile.ZipFile(out).namelist())
EOF
sha256sum out/dcpprobe2.exe
find "$PKG" -type f | sort
