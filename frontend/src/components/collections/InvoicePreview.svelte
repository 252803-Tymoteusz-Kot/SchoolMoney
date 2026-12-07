<script lang="ts">
  import { X, Printer, FileText } from 'lucide-svelte';
  import { invoiceHtml, invoiceNumber } from '../../lib/invoice';
  import type { Collection, CollectionInvoice } from '../../lib/types';

  let {
    invoice,
    collection,
    onClose,
  }: { invoice: CollectionInvoice; collection: Collection; onClose: () => void } = $props();

  let frame = $state<HTMLIFrameElement | null>(null);
  const html = $derived(invoiceHtml(invoice, collection));

  // Prints only the invoice document; in the print dialog choose "Zapisz jako PDF".
  function printPdf() {
    frame?.contentWindow?.focus();
    frame?.contentWindow?.print();
  }
</script>

<svelte:window onkeydown={(e) => e.key === 'Escape' && onClose()} />

<div class="fixed inset-0 z-[60] flex items-center justify-center bg-slate-900/60 p-4">
  <div class="w-full max-w-3xl h-[90vh] bg-white border border-slate-300 flex flex-col overflow-hidden border-t-4 border-t-indigo-600">
    <div class="flex items-center justify-between gap-3 px-5 py-3 bg-purple-700 text-white">
      <div class="flex items-center gap-2 min-w-0">
        <FileText class="w-5 h-5 shrink-0" />
        <div class="truncate">
          <div class="font-semibold text-sm truncate">Faktura {invoiceNumber(invoice)}</div>
          <div class="text-[11px] text-indigo-100 truncate">{invoice.title}</div>
        </div>
      </div>
      <div class="flex items-center gap-2 shrink-0">
        <button
          type="button"
          onclick={printPdf}
          class="px-3 py-1.5 bg-white text-indigo-700 text-xs font-bold flex items-center gap-1.5 hover:bg-indigo-50"
        >
          <Printer class="w-4 h-4" />
          Drukuj / Zapisz PDF
        </button>
        <button type="button" onclick={onClose} title="Zamknij" class="p-1.5 hover:bg-white/10">
          <X class="w-5 h-5" />
        </button>
      </div>
    </div>
    <iframe bind:this={frame} title="Podgląd faktury" srcdoc={html} class="flex-1 w-full bg-white"></iframe>
  </div>
</div>
