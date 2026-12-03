#!/bin/bash
# Assemble the real-device package: SD additional-app route
# (established by the WinCE SDK line, cycles 8/10):
#   <SD>\アプリ\JzProbe{A,B,C}\AppMain.exe + AppMain.blr + index.din (0 bytes)
# AppMain.blr is synthesised per-exe by the SDK sandbox build_blr.py
# (re-implements every check of the wceprj gate at RVA 0x12fe5c).
set -e
JZ=~/workspace/brain-analysis/work-jazelle
P=$JZ/probe
SB=~/workspace/wince-sdk-sandbox
PKG=$JZ/pkg
APP=$PKG/アプリ

rm -rf "$PKG"
mkdir -p "$APP/JzProbeA" "$APP/JzProbeB" "$APP/JzProbeC"

for pair in "a A" "b B" "c C"; do
  set -- $pair
  cp "$P/out/jzprobe_$1.exe" "$APP/JzProbe$2/AppMain.exe"
  python3 $SB/work/exec/build_blr.py "$APP/JzProbe$2/AppMain.exe" \
      "$APP/JzProbe$2/AppMain.blr"
  : > "$APP/JzProbe$2/index.din"
done

find "$PKG" -type f | sort
