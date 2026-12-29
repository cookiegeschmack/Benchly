#!/bin/bash
# Schnelle Prüfung aller Bausteine (etwa 15 Sekunden). Die Tests des Rechenkerns laufen nacheinander, damit sie sich nicht stören.
set -e
cd "$(dirname "$0")/.."
scripts/build_core.sh "$(uname -m)"
node scripts/test_web.mjs
for f in app/js/*.js app/uf/*.js; do node --check "$f"; done; echo "✓ JavaScript-Syntax"
CLI=".build/core/$(uname -m)/benchly-cli"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
"$CLI" cpu --seconds 0.4; "$CLI" cpu --seconds 0.3 --threads 1; "$CLI" ram --seconds 0.4; "$CLI" disk --seconds 0.5 --mb 64 --file "$T/disk.tmp"
[ ! -e "$T/disk.tmp" ] && [ ! -e "$T/disk.tmp.kopie" ] || { echo "❌ Testdatei wurde nicht gelöscht"; exit 1; }
if "$CLI" disk_seq_read --file "$T/fehlt.tmp" >/dev/null; then echo "❌ Fehlende Testdatei wurde nicht gemeldet"; exit 1; fi
echo "✓ Rechenkern"
