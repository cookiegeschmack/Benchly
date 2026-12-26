#!/bin/bash
# Schritt 1 jeder neuen Version: Prototyp nur für diesen Rechner bauen und starten. Nichts wird veröffentlicht.
#   scripts/prototype.sh                              → aktuelle Version
#   scripts/prototype.sh 0.2.0 "Neu: A; Neu: B"        → neue Version mit Changelog
#   --no-open  nicht starten     --no-test  Prüfungen überspringen
set -e
source "$(dirname "$0")/_config.sh"; cd "$ROOT"
OPEN=1; TEST=1; ARGS=()
for a in "$@"; do case "$a" in --no-open) OPEN="";; --no-test) TEST="";; *) ARGS+=("$a");; esac; done
VER="${ARGS[0]:-$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$INFO_PLIST")}"
[[ "$VER" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "❌ Version bitte als 1.2.3 angeben"; exit 1; }
python3 scripts/set_version.py "$INFO_PLIST" "$ROOT/$INDEX_HTML" "$ROOT/$CHANGELOG_JS" "$VER" "${ARGS[1]:-}"
bash scripts/build_mac_app.sh --prototype
[ -z "$TEST" ] || bash scripts/test.sh
mkdir -p "$ROOT/Benchly-Daten" "$ROOT/dist"       # Prototyp speichert seine Daten im Projektordner
printf '%s\n%s\n' "$VER" "$(uf_fingerprint)" > "$PROTO_INFO"
echo "🧪 Prototyp v$VER liegt bereit: $ROOT/$APP_NAME Prototyp.app"
echo "   Wenn alles passt: committen, dann scripts/publish_release.sh"
[ -z "$OPEN" ] || open "$ROOT/$APP_NAME Prototyp.app"
