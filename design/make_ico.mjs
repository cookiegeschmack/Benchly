// Erzeugt die Windows-Icons aus den fertigen Mac-Icons:  node design/make_ico.mjs
// Beide Formate enthalten PNG-Bilder, es wird also nichts neu gerechnet. 16 und 48 Pixel leitet Windows selbst ab.
import { readFileSync, writeFileSync } from 'node:fs';
const root = new URL('../', import.meta.url), wanted = { ic11: 32, ic12: 64, ic07: 128, ic08: 256 };
for (const [from, to] of [['macos/AppIcon.icns', 'windows/Benchly.ico'], ['macos/AppIconPrototyp.icns', 'windows/BenchlyPrototyp.ico']]) {
  const b = readFileSync(new URL(from, root)), pics = [];
  for (let i = 8; i < b.length; i += b.readUInt32BE(i + 4)) {
    const type = b.toString('latin1', i, i + 4), data = b.subarray(i + 8, i + b.readUInt32BE(i + 4));
    if (wanted[type] && data.readUInt32BE(0) === 0x89504e47 && data.readUInt32BE(16) === wanted[type]) pics.push({ size: wanted[type], data });
  }
  if (pics.length !== 4) throw new Error(`${from}: nur ${pics.length} von 4 Größen gefunden`);
  pics.sort((x, y) => x.size - y.size); const head = Buffer.alloc(6 + 16 * pics.length); head.writeUInt16LE(1, 2); head.writeUInt16LE(pics.length, 4); let at = head.length;
  pics.forEach((p, n) => { const o = 6 + 16 * n; head[o] = head[o + 1] = p.size & 255; head.writeUInt16LE(1, o + 4); head.writeUInt16LE(32, o + 6); head.writeUInt32LE(p.data.length, o + 8); head.writeUInt32LE(at, o + 12); at += p.data.length; });
  writeFileSync(new URL(to, root), Buffer.concat([head, ...pics.map(p => p.data)])); console.log(`✓ ${to} (${pics.map(p => p.size).join(', ')})`);
}
