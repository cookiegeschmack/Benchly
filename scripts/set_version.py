#!/usr/bin/env python3
"""Trägt eine Version in Info.plist und index.html ein und legt bei Bedarf einen Changelog-Eintrag an.
   set_version.py <plist> <index.html> <changelog.js> <version> [Notizen, mit ; getrennt]
   set_version.py --notes <changelog.js> <version>      gibt die Release-Notizen aus"""
import datetime, json, re, sys

def entry(src, ver):
    m = re.search(r"version: '%s'.*?title: (\"(?:[^\"\\]|\\.)*\"|'(?:[^'\\]|\\.)*').*?items: \[(.*?)\n\s*\]" % re.escape(ver), src, re.S)
    if not m: return None
    items = [a or b for a, b in re.findall(r"(?:'((?:[^'\\]|\\.)*)'|\"((?:[^\"\\]|\\.)*)\")", m.group(2))]
    return m.group(1)[1:-1], items

if sys.argv[1] == "--notes":
    e = entry(open(sys.argv[2], encoding="utf-8").read(), sys.argv[3])
    if not e: sys.exit(f"Kein Changelog-Eintrag für {sys.argv[3]}")
    print(f"## {e[0]}\n\n" + "\n".join(f"- {i}" for i in e[1])); sys.exit()

plist, index, log, ver = sys.argv[1:5]; notes = sys.argv[5] if len(sys.argv) > 5 else ""
t = open(plist, encoding="utf-8").read()
for k in ("CFBundleShortVersionString", "CFBundleVersion"):
    t = re.sub(rf"(<key>{k}</key>\s*<string>)[^<]+", rf"\g<1>{ver}", t)
open(plist, "w", encoding="utf-8").write(t)
h = open(index, encoding="utf-8").read()
open(index, "w", encoding="utf-8").write(re.sub(r'(<meta name="app-version" content=")[^"]*', rf"\g<1>{ver}", h))
s = open(log, encoding="utf-8").read()
if not entry(s, ver):
    items = [x.strip() for x in notes.split(";") if x.strip()]
    if not items: sys.exit(f"Für v{ver} fehlt der Changelog-Eintrag. Gib als zweites Argument an, was neu ist.")
    e = f"\n  {{\n    version: '{ver}',\n    date: '{datetime.date.today().isoformat()}',\n    title: {json.dumps(items[0] if len(items) == 1 else 'Neu in dieser Version', ensure_ascii=False)},\n    items: [\n" + ",\n".join("      " + json.dumps(i, ensure_ascii=False) for i in items) + "\n    ]\n  },"
    open(log, "w", encoding="utf-8").write(s.replace("// @@CHANGELOG_START@@", "// @@CHANGELOG_START@@" + e, 1))
    print(f"  ✓ Changelog-Eintrag für v{ver} angelegt")
