#!/bin/bash
# Schritt 2: getesteten Prototyp als Release veröffentlichen. Alle installierten Benchly-Kopien bieten das Update danach an.
#   scripts/publish_release.sh             fragt nach, ob der Prototyp getestet wurde
#   scripts/publish_release.sh --check     prüft nur, ob ein Release möglich wäre
set -e
source "$(dirname "$0")/_config.sh"; cd "$ROOT"
stop() { echo "❌ $1"; exit 1; }
VER=$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$INFO_PLIST"); TAG="v$VER"
[ -f "$PROTO_INFO" ] || stop "Es gibt noch keinen Prototyp. Zuerst: scripts/prototype.sh"
[ "$(sed -n 1p "$PROTO_INFO")" = "$VER" ] || stop "Der Prototyp hat eine andere Version als $VER. Zuerst: scripts/prototype.sh"
[ "$(sed -n 2p "$PROTO_INFO")" = "$(uf_fingerprint)" ] || stop "Seit dem Prototyp wurde etwas geändert. Bitte neu bauen und testen: scripts/prototype.sh"
[ "$(git branch --show-current)" = "main" ] || stop "Releases entstehen nur vom Branch main."
[ -z "$(git status --porcelain)" ] || stop "Es gibt nicht committete Änderungen."
git fetch -q origin main && [ -z "$(git log HEAD..origin/main --oneline)" ] || stop "Auf GitHub liegen neuere Commits. Zuerst: git pull"
gh release view "$TAG" --repo "$GITHUB_REPO" >/dev/null 2>&1 && stop "$TAG ist schon veröffentlicht. Für eine neue Version: scripts/prototype.sh <Version> \"Was ist neu\""
NOTES="$(mktemp)"; python3 scripts/set_version.py --notes "$ROOT/$CHANGELOG_JS" "$VER" > "$NOTES"
echo "━━━ Release $APP_NAME $TAG ━━━"; cat "$NOTES"; echo
[ "${1:-}" = "--check" ] && { echo "✅ Bereit zur Veröffentlichung."; exit 0; }
read -r -p "Hast du den Prototyp v$VER selbst getestet und soll er an alle Nutzer gehen? (ja/nein) " a
[ "$a" = "ja" ] || stop "Abgebrochen, nichts wurde veröffentlicht."
bash scripts/build_dmg.sh
git push -q origin main
gh release create "$TAG" "$DMG" --repo "$GITHUB_REPO" --target "$(git rev-parse HEAD)" --title "$APP_NAME $TAG" --notes-file "$NOTES" --latest
rm -f "$NOTES"
echo "✅ $TAG ist veröffentlicht: https://github.com/$GITHUB_REPO/releases/tag/$TAG"
echo "   Benchly.exe baut GitHub jetzt und legt sie in einigen Minuten dazu: https://github.com/$GITHUB_REPO/actions/workflows/windows.yml"
