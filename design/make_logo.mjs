// Erzeugt alle Benchly-Logos als SVG. Aufruf: node design/make_logo.mjs
// Jeder Splitter besteht aus zwei Facetten (hell/dunkel), getrennt durch einen Grat von der Spitze zum Knick.
import { writeFileSync, mkdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
const here = dirname(fileURLToPath(import.meta.url));
const out = join(here, 'logo'); mkdirSync(out, { recursive: true });
const P = a => a.map(p => p.map(n => +n.toFixed(1)).join(',')).join(' ');

const defs = `<defs>
  <linearGradient id="hot" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#FFC24B"/><stop offset=".5" stop-color="#FF7A2F"/><stop offset="1" stop-color="#F2453D"/></linearGradient>
  <linearGradient id="deep" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#F58A1F"/><stop offset=".55" stop-color="#DE4A25"/><stop offset="1" stop-color="#A81F45"/></linearGradient>
  <linearGradient id="bg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#232733"/><stop offset="1" stop-color="#0B0D13"/></linearGradient>
</defs>`;

// Variante A „Splitter-B“: drei Splitter ergeben ein B
const B = [
  { light: [[236,96],[372,262],[318,930]],  dark: [[236,96],[318,930],[236,800]] },
  { light: [[420,150],[806,352],[522,352]], dark: [[806,352],[420,486],[522,352]] },
  { light: [[420,534],[880,716],[536,712]], dark: [[880,716],[402,930],[536,712]] },
];
// Variante B „Ausschlag“: Klingen fächern wie Tacho-Nadeln auf und werden nach oben länger
const fan = [[8, 430, 40], [30, 560, 50], [52, 720, 60], [74, 900, 66]].map(([deg, len, w]) => {
  const o = [150, 880], r = deg * Math.PI / 180, d = [Math.cos(r), -Math.sin(r)], n = [-d[1], d[0]];
  const s = [o[0] + d[0]*110, o[1] + d[1]*110], t = [o[0] + d[0]*len, o[1] + d[1]*len], k = .62;
  const m = [s[0] + (t[0]-s[0])*k, s[1] + (t[1]-s[1])*k];
  const a = [m[0] - n[0]*w, m[1] - n[1]*w], b = [m[0] + n[0]*w*.35, m[1] + n[1]*w*.35];
  return { light: [s, a, t], dark: [s, t, b] };
});
// Variante C „Aufstieg“: drei Klingen als steigende Balken
const rise = [
  { light: [[150,900],[330,560],[262,900]], dark: [[330,560],[392,842],[262,900]] },
  { light: [[402,880],[610,340],[540,860]], dark: [[610,340],[668,792],[540,860]] },
  { light: [[678,832],[904,96],[822,800]],  dark: [[904,96],[930,722],[822,800]] },
];

// Variante D/E „Engel“: kantige Figur, die Splitter bilden die Flügel (rechte Seite definiert, links gespiegelt)
const mid = (a, b, t = .5) => [a[0] + (b[0]-a[0])*t, a[1] + (b[1]-a[1])*t];
const feather = (inner, tip, knick) => { const q = mid(inner, knick, .55); return { light: [inner, tip, q], dark: [q, tip, knick] }; };
const mirror = x => ({ light: x.light.map(([a, b]) => [1024 - a, b]), dark: x.dark.map(([a, b]) => [1024 - a, b]) });
const wing = [feather([598,452],[1010,96],[806,410]), feather([606,498],[1064,408],[812,566]), feather([598,546],[930,694],[724,700])];
const head = { light: [[512,206],[448,274],[512,356]], dark: [[512,206],[576,274],[512,356]] };
const halo = { light: [[398,170],[512,122],[512,140]], dark: [[512,122],[626,170],[512,140]] };
const engelA = [...wing, ...wing.map(mirror), head, halo, { light: [[512,384],[438,470],[512,960]], dark: [[512,384],[586,470],[512,960]] }];
const engelB = [...wing, ...wing.map(mirror), head, halo, { light: [[512,384],[392,890],[512,948]], dark: [[512,384],[632,890],[512,948]] }];

// Die dunkle Facette liegt als ganzer Umriss unter der hellen, damit am Grat keine Naht durchscheint.
const outline = x => { // Umriss = beide Facetten ohne die gemeinsame Kante
  const same = (a, b) => a[0] === b[0] && a[1] === b[1];
  const only = (p, q) => p.filter(a => !q.some(b => same(a, b)));
  const shared = x.light.filter(a => x.dark.some(b => same(a, b)));
  return [shared[0], only(x.light, x.dark)[0], shared[1], only(x.dark, x.light)[0]];
};
const mark = (s, l = 'url(#hot)', d = 'url(#deep)') => s.map(x => `<polygon points="${P(outline(x))}" fill="${d}"/><polygon points="${P(x.light)}" fill="${l}"/>`).join('\n  ');
const flat = (s, c) => s.map(x => `<polygon points="${P(outline(x))}" fill="${c}"/>`).join('\n  ');
const box = s => { const p = s.flatMap(x => [...x.light, ...x.dark]), X = p.map(a => a[0]), Y = p.map(a => a[1]);
  return [(Math.min(...X)+Math.max(...X))/2, (Math.min(...Y)+Math.max(...Y))/2, Math.max(Math.max(...X)-Math.min(...X), Math.max(...Y)-Math.min(...Y))]; };
const centered = (s, size, body = mark(s)) => { const [cx, cy, m] = box(s); return `<g transform="translate(512 512) scale(${(size/m).toFixed(4)}) translate(${(-cx).toFixed(1)} ${(-cy).toFixed(1)})">${body}</g>`; };
const svg = (body, vb = '0 0 1024 1024') => `<svg xmlns="http://www.w3.org/2000/svg" viewBox="${vb}">${defs}\n  ${body}\n</svg>\n`;
const icon = (s, extra = '', size = s.length > 6 ? 710 : 560) => svg(`<rect x="100" y="100" width="824" height="824" rx="186" fill="url(#bg)"/><rect x="102" y="102" width="820" height="820" rx="184" fill="none" stroke="#fff" stroke-opacity=".09" stroke-width="4"/>
  ${centered(s, size)}${extra}`);
// Prototyp: gestreifte Ecke, damit man Testversion und Release im Dock nicht verwechselt
const proto = `<clipPath id="sq"><rect x="100" y="100" width="824" height="824" rx="186"/></clipPath>
  <g clip-path="url(#sq)"><g transform="translate(924 924) rotate(-45)"><rect x="-500" y="-250" width="1000" height="118" fill="#2EC5D3"/>${
  [...Array(14)].map((_, i) => `<polygon points="${-500 + i*76},-132 ${-462 + i*76},-132 ${-420 + i*76},-250 ${-458 + i*76},-250" fill="#0B0D13" fill-opacity=".85"/>`).join('')}</g></g>`;

for (const [name, s] of Object.entries({ 'a-splitter-b': B, 'b-ausschlag': fan, 'c-aufstieg': rise, 'd-engel-klinge': engelA, 'e-engel-gewand': engelB })) {
  writeFileSync(join(out, `${name}.svg`), svg(centered(s, 860)));
  writeFileSync(join(out, `${name}-icon.svg`), icon(s));
}
// Hauptlogo: hier B, engelA oder engelB eintragen, danach design/make_icons.sh ausführen
const MAIN = engelB;
const app = join(here, '..', 'app', 'img'); mkdirSync(app, { recursive: true });
writeFileSync(join(app, 'logo.svg'), svg(centered(MAIN, 940)));
writeFileSync(join(out, 'benchly-weiss.svg'), svg(centered(MAIN, 860, flat(MAIN, '#FFFFFF'))));
writeFileSync(join(out, 'benchly-schwarz.svg'), svg(centered(MAIN, 860, flat(MAIN, '#11131A'))));
writeFileSync(join(out, 'app-icon.svg'), icon(MAIN));
// Für 16 und 32 Pixel: größer und ohne Heiligenschein, der dort nur als Fleck erscheint
writeFileSync(join(out, 'app-icon-klein.svg'), icon(MAIN.filter(x => x !== halo), '', MAIN.length > 6 ? 780 : 620));
writeFileSync(join(out, 'app-icon-prototyp.svg'), icon(MAIN, proto));
