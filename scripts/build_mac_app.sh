#!/bin/bash
# Baut Benchly.app ohne Xcode-Projekt (nach dem Vorbild von Updatefeature, erweitert um den C++-Rechenkern).
#   scripts/build_mac_app.sh              → Benchly.app (Apple Silicon + Intel)
#   scripts/build_mac_app.sh --prototype  → „Benchly Prototyp.app“ mit eigenem Icon und eigener Kennung
#   ARCHS="arm64" scripts/build_mac_app.sh  → nur eine Architektur (schneller beim Entwickeln)
set -e
source "$(dirname "$0")/_config.sh"
cd "$ROOT"
[ "${1:-}" = "--prototype" ] && PROTO=1 || PROTO=""
[ -n "$PROTO" ] && APP="$ROOT/$APP_NAME Prototyp.app" && APP_ICON="macos/AppIconPrototyp.icns"

VERSION=$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$INFO_PLIST")
export MIN_MACOS=$(/usr/libexec/PlistBuddy -c "Print :LSMinimumSystemVersion" "$INFO_PLIST")
read -ra ARCH_LIST <<< "${ARCHS:-arm64 x86_64}"
echo "▶︎ Baue $(basename "$APP") v$VERSION (${ARCH_LIST[*]}) …"
B="$ROOT/.build/app"; mkdir -p "$B"
scripts/build_core.sh "${ARCH_LIST[@]}"

SOURCES=(); for s in $SWIFT_SOURCES; do SOURCES+=("$ROOT/$s"); done
pids=(); BINS=()
for a in "${ARCH_LIST[@]}"; do      # Architekturen gleichzeitig übersetzen, unveränderte überspringen
  BINS+=("$B/$a")
  if [ -f "$B/$a" ] && [ -z "$(find macos/*.swift macos/Bridging.h ".build/core/$a/libbenchly.a" -newer "$B/$a")" ]; then pids+=(""); continue; fi
  # Aktuelle Werkzeuge liefern die Swift-Kompatibilitätsbibliotheken nicht mehr für Intel. Benchly nutzt keine Swift-Concurrency und kommt ohne sie aus.
  COMPAT=(); [ "$a" = x86_64 ] && COMPAT=(-runtime-compatibility-version none)
  swiftc ${COMPAT[@]+"${COMPAT[@]}"} -module-cache-path "$ROOT/.build/modules-$a" -O -target "$a-apple-macos$MIN_MACOS" -import-objc-header macos/Bridging.h "${SOURCES[@]}" \
    ".build/core/$a/libbenchly.a" -lc++ -o "$B/$a" 2>"$B/$a.log" & pids+=($!)
done
for i in "${!pids[@]}"; do [ -z "${pids[$i]}" ] || wait "${pids[$i]}" || { grep -E "error" "$B/${ARCH_LIST[$i]}.log" || cat "$B/${ARCH_LIST[$i]}.log"; echo "❌ Build für ${ARCH_LIST[$i]} fehlgeschlagen"; exit 1; }; done

T="$B/bundle.app"; rm -rf "$T"; mkdir -p "$T/Contents/MacOS" "$T/Contents/Resources"
lipo -create "${BINS[@]}" -output "$T/Contents/MacOS/$APP_NAME"; strip -x "$T/Contents/MacOS/$APP_NAME" 2>/dev/null || true
BIN_MIN=$(vtool -show-build "$T/Contents/MacOS/$APP_NAME" | awk '/minos/ {print $2; exit}')
[ "$BIN_MIN" = "$MIN_MACOS" ] || { echo "❌ Binary verlangt macOS $BIN_MIN statt $MIN_MACOS"; exit 1; }
cp "$INFO_PLIST" "$T/Contents/Info.plist"; cp macos/Shaders.metal "$T/Contents/Resources/"; cp "$APP_ICON" "$T/Contents/Resources/AppIcon.icns"
cp -R "$WEB_DIR" "$T/Contents/Resources/app"
PB() { /usr/libexec/PlistBuddy -c "$1" "$T/Contents/Info.plist"; }
PB "Add :BenchlyBuild string $(date +%Y-%m-%d\ %H:%M)$(git rev-parse --short HEAD 2>/dev/null | sed 's/^/ · /')"
if [ -n "$PROTO" ]; then PB "Add :BenchlyChannel string prototype"; PB "Set :CFBundleIdentifier io.github.cookiegeschmack.benchly.prototyp"; PB "Set :CFBundleDisplayName Benchly Prototyp"; fi
find "$T" \( -name ".DS_Store" -o -name "._*" \) -delete; xattr -cr "$T"
codesign --force --sign - "$T" 2>/dev/null; codesign --verify --strict "$T"
rm -rf "$APP"; mv "$T" "$APP"
/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f "$APP" 2>/dev/null || true
echo "✅ Fertig: $APP ($(du -sh "$APP" | cut -f1 | tr -d ' '))"
