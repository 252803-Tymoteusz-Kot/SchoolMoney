// Generates a printable invoice/receipt document for a collection expense. The app shows it
// in an in-page preview (iframe) and prints it to PDF ("Zapisz jako PDF") — no pop-ups needed.
import type { Collection, CollectionInvoice } from './types';

function esc(v: unknown): string {
  return String(v ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]!);
}

function money(n: number): string {
  return `${n.toLocaleString('pl-PL', { minimumFractionDigits: 2, maximumFractionDigits: 2 })} zł`;
}

export function invoiceNumber(inv: CollectionInvoice): string {
  const d = new Date(inv.created_at);
  const year = Number.isNaN(d.getTime()) ? new Date().getFullYear() : d.getFullYear();
  return `SM/${year}/${inv.id.replace(/-/g, '').slice(0, 6).toUpperCase()}`;
}

export function invoiceHtml(inv: CollectionInvoice, col: Collection): string {
  const issued = new Date(inv.created_at);
  const issuedText = Number.isNaN(issued.getTime()) ? inv.created_at : issued.toLocaleDateString('pl-PL');
  const number = invoiceNumber(inv);

  const html = `<!doctype html>
<html lang="pl"><head><meta charset="utf-8"><title>Faktura ${esc(number)}</title>
<style>
  @page { size: A4; margin: 18mm; }
  * { box-sizing: border-box; }
  body { font-family: "Segoe UI", Inter, Arial, sans-serif; color: #0f172a; margin: 0; padding: 32px; }
  .top { display: flex; justify-content: space-between; align-items: flex-start; border-bottom: 3px solid #4f46e5; padding-bottom: 16px; }
  .brand { font-size: 22px; font-weight: 800; } .brand span { color: #4f46e5; }
  .muted { color: #64748b; font-size: 12px; }
  h1 { font-size: 20px; margin: 0 0 4px; text-align: right; }
  .grid { display: grid; grid-template-columns: 1fr 1fr; gap: 16px; margin: 24px 0; }
  .box { border: 1px solid #e2e8f0; border-radius: 10px; padding: 14px; font-size: 13px; line-height: 1.6; }
  .box b { display: block; font-size: 11px; text-transform: uppercase; letter-spacing: .05em; color: #64748b; margin-bottom: 4px; }
  table { width: 100%; border-collapse: collapse; font-size: 13px; margin-top: 8px; }
  th { background: #f1f5f9; text-align: left; padding: 10px; font-size: 11px; text-transform: uppercase; color: #475569; }
  td { padding: 12px 10px; border-bottom: 1px solid #e2e8f0; }
  .r { text-align: right; } .total { font-size: 16px; font-weight: 800; }
  .foot { margin-top: 40px; font-size: 11px; color: #64748b; border-top: 1px solid #e2e8f0; padding-top: 12px; }
  .noprint { margin-top: 24px; text-align: center; }
  .noprint button { background: #4f46e5; color: #fff; border: 0; border-radius: 10px; padding: 10px 18px; font-weight: 700; cursor: pointer; }
  @media print { body { padding: 0; } .noprint { display: none; } }
</style></head>
<body>
  <div class="top">
    <div><div class="brand">School<span>Money</span></div><div class="muted">Dokument rozliczenia zbiórki klasowej</div></div>
    <div><h1>Faktura / rachunek</h1><div class="muted" style="text-align:right">Nr ${esc(number)}<br>Data dodania: ${esc(issuedText)}</div></div>
  </div>
  <div class="grid">
    <div class="box"><b>Zbiórka</b>${esc(col.title)}<br>${esc(col.class_name ?? '')}<br>Subkonto: ${esc(col.iban)}</div>
    <div class="box"><b>Rozliczający (Skarbnik)</b>${esc(inv.uploader_name || col.author_name || '')}<br>Okres zbiórki: ${esc(col.start_date)} – ${esc(col.end_date)}</div>
  </div>
  <table>
    <thead><tr><th>Lp.</th><th>Opis zakupu</th><th class="r">Kwota brutto</th></tr></thead>
    <tbody><tr><td>1</td><td>${esc(inv.title)}</td><td class="r">${esc(money(inv.amount))}</td></tr></tbody>
    <tfoot><tr><td></td><td class="r total">Razem do rozliczenia:</td><td class="r total">${esc(money(inv.amount))}</td></tr></tfoot>
  </table>
  <div class="foot">Dokument wygenerowany automatycznie przez system SchoolMoney na podstawie wydatku zarejestrowanego przez Skarbnika.
  Jest jawny dla wszystkich rodziców klasy ${esc(col.class_name ?? '')}.</div>
</body></html>`;
  return html;
}
