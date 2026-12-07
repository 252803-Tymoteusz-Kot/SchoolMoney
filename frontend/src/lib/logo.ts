// Automatically generated collection logos: a flat, stamp-like square with the
// initials of the collection, in one of a few muted ink colours derived from its
// id/title. No URLs to enter, works offline.
const PALETTE: [string, string][] = [
  // [card tint, ink]
  ['#e6f0e1', '#1d2b22'],
  ['#eef6f0', '#2c7a45'],
  ['#fbf5e8', '#7c4e15'],
  ['#fbf0ec', '#9d2e0c'],
  ['#f0f2ee', '#34413a'],
];

function hash(text: string): number {
  let h = 0;
  for (const ch of text) h = (h * 31 + ch.charCodeAt(0)) >>> 0;
  return h;
}

function initials(title: string): string {
  const words = title
    .replace(/\(.*?\)/g, ' ')
    .replace(/[^\p{L}\p{N}\s]/gu, ' ') // drop quotes, dashes and other punctuation
    .split(/\s+/)
    .filter((w) => w.length > 2 || /^\d+$/.test(w));
  const letters = words.slice(0, 2).map((w) => w[0].toUpperCase());
  return letters.join('') || (title.trim()[0] ?? '?').toUpperCase();
}

export function collectionLogo(col: { id?: string; title: string; logo_url?: string | null }): string {
  if (col.logo_url && col.logo_url.startsWith('data:')) return col.logo_url;
  const [paper, ink] = PALETTE[hash(col.id || col.title) % PALETTE.length];
  const text = initials(col.title);
  const svg =
    `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">` +
    `<rect x="1.5" y="1.5" width="61" height="61" rx="2" fill="${paper}" stroke="${ink}" stroke-width="3"/>` +
    `<line x1="10" y1="47" x2="54" y2="47" stroke="${ink}" stroke-width="1.5" stroke-opacity="0.35"/>` +
    `<text x="32" y="41" text-anchor="middle" font-family="Familjen Grotesk,Segoe UI,Arial,sans-serif" font-size="26" font-weight="700" fill="${ink}">${text}</text>` +
    `</svg>`;
  return `data:image/svg+xml;charset=utf-8,${encodeURIComponent(svg)}`;
}
