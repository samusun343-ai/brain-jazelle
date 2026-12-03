#!/bin/bash
# Build the DCP/PXP/OCRAM mapping probe with the established chain
# (same as work-jazelle/probe/build_probe_e.sh):
#   clang-19 -> ld.lld-19 -r -> pe-link47.py --entry ce_entry
#   AppMain.blr via work-jazelle/tools/blr_build.py (prints verify:)
# Package: pkg/アプリ/DcpProbe/{AppMain.exe, AppMain.blr, index.din}
#          + README-dcpprobe.txt, zipped to dcpprobe.zip.
set -e
cd "$(dirname "$0")"
JZ=~/workspace/sandboxes/javazele/work-jazelle
TC=$JZ/tools/toolchain19/usr/lib/llvm-19/bin
export LD_LIBRARY_PATH=$JZ/tools/toolchain19/usr/lib/llvm-19/lib:$JZ/tools/toolchain19/usr/lib/x86_64-linux-gnu
CLANG=$TC/clang-19; LLD=$TC/ld.lld
CFLAGS="-target arm-none-eabi -march=armv5te -mfloat-abi=soft -ffreestanding -fshort-wchar -O1 -g0"
mkdir -p out

$CLANG $CFLAGS -c probe_dcp.c -o out/probe_dcp.o
$LLD -r out/probe_dcp.o -o out/probe_dcp_combined.o
python3 $JZ/tools/pe-link47.py out/probe_dcp_combined.o out/dcpprobe.exe --entry ce_entry
ls -lh out/dcpprobe.exe
python3 -c "import json;d=json.load(open('out/dcpprobe.exe.imports.json'));print('imports:',d)"

PKG=pkg
APP=$PKG/アプリ/DcpProbe
rm -rf "$PKG"
mkdir -p "$APP"
cp out/dcpprobe.exe "$APP/AppMain.exe"
python3 $JZ/tools/blr_build.py "$APP/AppMain.exe" "$APP/AppMain.blr"
: > "$APP/index.din"
cp README-dcpprobe.txt "$PKG/README-dcpprobe.txt"

python3 - << 'EOF'
import zipfile, os, hashlib
out = 'dcpprobe.zip'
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
sha256sum out/dcpprobe.exe
find "$PKG" -type f | sort
