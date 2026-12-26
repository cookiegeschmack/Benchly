#!/bin/bash
# Baut aus den SVG-Logos die .icns-Dateien für macOS und die PNGs für Oberfläche und README.
set -e
cd "$(dirname "$0")/.."
node design/make_logo.mjs
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
swiftc -O design/render.swift -o "$T/render"
for v in app-icon:AppIcon app-icon-prototyp:AppIconPrototyp; do
  S="$T/${v#*:}.iconset"; mkdir -p "$S"
  for n in 16 32 128 256 512; do
    [ $n -eq 16 ] && [ "${v%%:*}" = app-icon ] && f=app-icon-klein || f="${v%%:*}"
    "$T/render" "design/logo/$f.svg" "$S/icon_${n}x${n}.png" $n
    "$T/render" "design/logo/$f.svg" "$S/icon_${n}x${n}@2x.png" $((n*2))
  done
  iconutil -c icns "$S" -o "macos/${v#*:}.icns"
done
"$T/render" design/logo/app-icon.svg app/img/icon-256.png 256
echo "✅ Icons gebaut"
