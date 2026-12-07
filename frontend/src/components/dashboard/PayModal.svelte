<script module lang="ts">
  export interface DueRow {
    collectionId: string;
    collectionTitle: string;
    childId: string;
    childName: string;
    remaining: number;
    endDate: string;
  }
</script>

<script lang="ts">
  import { zl } from '../../lib/money';
  import { api } from '../../lib/api/schoolmoney';
  import { auth } from '../../lib/state/auth.svelte';
  import { X } from 'lucide-svelte';

  let {
    rows,
    onClose,
    onPaid,
    onTopup,
  }: { rows: DueRow[]; onClose: () => void; onPaid: () => void; onTopup?: () => void } = $props();

  let selected = $state<string>('');
  let amount = $state<number>(0);
  let busy = $state<boolean>(false);
  let error = $state<string | null>(null);

  const row = $derived(rows.find((r) => r.collectionId + r.childId === selected) ?? rows[0]);
  const notEnough = $derived(amount > auth.balance);

  // preselect the first item and its full remaining amount
  $effect(() => {
    if (rows.length && !selected) {
      selected = rows[0].collectionId + rows[0].childId;
      amount = rows[0].remaining;
    }
  });

  function pick(key: string) {
    selected = key;
    const r = rows.find((x) => x.collectionId + x.childId === key);
    if (r) amount = r.remaining;
  }

  async function pay(e: Event) {
    e.preventDefault();
    if (!row) return;
    busy = true;
    error = null;
    try {
      const res = await api.collections.pay(row.collectionId, row.childId, amount);
      auth.updateBalance(res.payer_new_balance);
      onPaid();
    } catch (err: unknown) {
      error = (err as Error).message || 'Płatność się nie udała';
    } finally {
      busy = false;
    }
  }
</script>

<svelte:window onkeydown={(e) => e.key === 'Escape' && onClose()} />

<div class="fixed inset-0 z-50 flex items-center justify-center bg-slate-900/50 p-4" role="dialog" aria-modal="true" aria-labelledby="pay-title">
  <form onsubmit={pay} class="w-full max-w-md bg-white border border-slate-300">
    <div class="flex items-center justify-between px-6 pt-5">
      <h2 id="pay-title" class="text-xl">Zapłać składkę</h2>
      <button type="button" onclick={onClose} aria-label="Zamknij" class="p-1 text-slate-500 hover:text-slate-900"><X class="w-5 h-5" /></button>
    </div>

    <div class="px-6 py-5 space-y-5">
      {#if rows.length > 1}
        <fieldset class="space-y-2">
          <legend class="text-sm text-slate-600 mb-1">Za co płacisz?</legend>
          {#each rows as r (r.collectionId + r.childId)}
            {@const key = r.collectionId + r.childId}
            <label class="flex items-start gap-3 p-3 border cursor-pointer {selected === key ? 'border-slate-900 bg-slate-50' : 'border-slate-200 hover:border-slate-400'}">
              <input type="radio" name="due" class="mt-1 accent-slate-900" checked={selected === key} onchange={() => pick(key)} />
              <span class="flex-1">
                <span class="block font-semibold">{r.collectionTitle}</span>
                <span class="block text-sm text-slate-500">{r.childName}, termin {r.endDate}</span>
              </span>
              <span class="font-semibold tabular-nums text-rose-600">{zl(r.remaining)}</span>
            </label>
          {/each}
        </fieldset>
      {:else if row}
        <div>
          <p class="font-semibold">{row.collectionTitle}</p>
          <p class="text-sm text-slate-500">{row.childName}, termin {row.endDate}. Zostało {zl(row.remaining)}.</p>
        </div>
      {/if}

      <div>
        <label for="pay-amount" class="block text-sm text-slate-600 mb-1">Kwota (możesz zapłacić w ratach)</label>
        <div class="flex items-center border border-slate-300 focus-within:border-slate-900">
          <input id="pay-amount" type="number" min="0.01" step="0.01" max={row?.remaining} required bind:value={amount}
            class="flex-1 px-3 py-2.5 text-lg font-semibold tabular-nums outline-none" />
          <span class="px-3 text-slate-500">zł</span>
        </div>
        <p class="text-sm mt-2 {notEnough ? 'text-rose-600' : 'text-slate-500'}">
          Na koncie masz {zl(auth.balance)}.
          {#if notEnough}
            To za mało na tę kwotę.
            {#if onTopup}<button type="button" class="underline font-semibold" onclick={onTopup}>Doładuj konto</button>{/if}
          {/if}
        </p>
      </div>

      {#if error}
        <p class="p-3 bg-rose-50 border border-rose-200 text-rose-700 text-sm">{error}</p>
      {/if}
    </div>

    <div class="flex justify-end gap-2 px-6 pb-6">
      <button type="button" onclick={onClose} class="px-4 py-2.5 text-slate-600 hover:text-slate-900">Anuluj</button>
      <button type="submit" disabled={busy || notEnough || amount <= 0}
        class="px-5 py-2.5 bg-slate-900 hover:bg-slate-700 text-white font-semibold disabled:opacity-40">
        {busy ? 'Płacenie…' : `Zapłać ${zl((+amount || 0))}`}
      </button>
    </div>
  </form>
</div>
