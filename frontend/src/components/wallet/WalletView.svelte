<script lang="ts">
  import { zl } from '../../lib/money';
  import { auth } from '../../lib/state/auth.svelte';
  import { api } from '../../lib/api/schoolmoney';
  import { onSync } from '../../lib/state/sync.svelte';
  import type { Wallet as WalletType } from '../../lib/types';
  import {
    ArrowDownLeft,
    Coins,
    Copy,
    Check,
    AlertCircle,
    CheckCircle,
    Building2,
    Plus,
    Send
  } from 'lucide-svelte';

  let { onOpenTopup }: { onOpenTopup?: () => void } = $props();

  let walletData = $state<WalletType | null>(null);
  let loading = $state<boolean>(true);
  let error = $state<string | null>(null);
  let successMsg = $state<string | null>(null);
  let copied = $state<boolean>(false);

  // Topup state
  let topupAmount = $state<number>(100);

  // External transfer state
  let transferAmount = $state<number>(50);
  let externalIban = $state<string>('');

  $effect(() => {
    loadWallet();
  });
  // Live updates (incoming refunds, payouts, closed collections...).
  onSync(() => loadWallet(true));

  async function loadWallet(silent = false) {
    if (!silent) {
      loading = true;
      error = null;
    }
    try {
      const w = await api.wallet.get();
      walletData = w;
      auth.updateBalance(w.balance);
      if (!silent) externalIban = w.external_iban || 'PL99111122223333444455556666';
    } catch (e: unknown) {
      if (!silent) error = (e as Error).message || 'Błąd pobierania danych portfela';
    } finally {
      loading = false;
    }
  }

  function copyIban() {
    if (!walletData?.iban) return;
    navigator.clipboard.writeText(walletData.iban);
    copied = true;
    setTimeout(() => (copied = false), 2000);
  }

  async function handleTopup() {
    if (topupAmount <= 0) return;
    error = null;
    successMsg = null;
    try {
      const res = await api.wallet.topup(topupAmount);
      auth.updateBalance(res.new_balance);
      successMsg = `Doładowano konto o ${zl(topupAmount)}.`;
      await loadWallet();
      setTimeout(() => (successMsg = null), 2500);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd doładowania konta';
    }
  }

  async function handleExternalTransfer() {
    if (transferAmount <= 0) return;
    if (transferAmount > (walletData?.balance ?? 0)) {
      error = 'Kwota przelewu przekracza dostępne saldo!';
      return;
    }
    error = null;
    successMsg = null;
    try {
      const res = await api.wallet.externalTransfer(transferAmount, externalIban);
      auth.updateBalance(res.new_balance);
      successMsg = `Wysłano ${zl(transferAmount)} na konto ${externalIban}.`;
      await loadWallet();
      setTimeout(() => (successMsg = null), 3500);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd wykonania przelewu zewnętrznego';
    }
  }
</script>

<div class="space-y-6">
  <!-- Header -->
  <div class="flex flex-col sm:flex-row sm:items-center sm:justify-between gap-4">
    <div>
      <h1 class="text-3xl font-bold text-slate-900">Portfel
      </h1>
      <p class="text-xs text-slate-500 mt-1">
        Rachunek rozliczeniowy użytkownika: zasilenie konta, przelewy zewnętrzne oraz ewidencja operacji.
      </p>
    </div>
    {#if onOpenTopup}
      <button
        onclick={onOpenTopup}
        class="px-4 py-2 bg-emerald-600 hover:bg-emerald-500 text-white font-semibold text-xs flex items-center gap-1.5 w-fit"
      >
        <Plus class="w-4 h-4" />
        Doładuj
      </button>
    {/if}
  </div>

  {#if error}
    <div class="p-3.5 bg-rose-50 border border-rose-200 text-rose-600 text-xs flex items-center gap-2">
      <AlertCircle class="w-4 h-4 shrink-0" />
      <span>{error}</span>
    </div>
  {/if}

  {#if successMsg}
    <div class="p-3.5 bg-emerald-50 border border-emerald-200 text-emerald-600 text-xs flex items-center gap-2">
      <CheckCircle class="w-4 h-4 shrink-0" />
      <span>{successMsg}</span>
    </div>
  {/if}

  <!-- Account Card & Balance -->
  <div class="grid grid-cols-1 md:grid-cols-3 gap-6">
    <div class="md:col-span-2 p-6 border border-slate-200 relative overflow-hidden flex flex-col justify-between">
      <div>
        <div class="flex items-center justify-between mb-4">
          <div class="flex items-center gap-2 text-xs font-semibold text-emerald-600">
            <Coins class="w-4 h-4" />
            Konto w SchoolMoney
          </div>
          <span class="px-2.5 py-0.5 text-[10px] font-bold bg-emerald-100 text-emerald-700 border border-emerald-200">
            aktywne
          </span>
        </div>

        <div class="mb-4">
          <span class="text-xs text-slate-500 block mb-1">Dostępne środki:</span>
          <div class="text-3xl sm:text-4xl font-semibold text-slate-900 tracking-tight">
            {zl(walletData?.balance ?? auth.balance)}
          </div>
        </div>

        <div class="p-3 bg-white border border-slate-200 flex items-center justify-between gap-3">
          <div class="overflow-hidden">
            <span class="text-[10px] text-slate-500 block">Numer konta:</span>
            <span class="font-mono text-xs sm:text-sm font-bold text-slate-800 truncate block">
              {walletData?.iban || 'PL--------------------------'}
            </span>
          </div>
          <button
            onclick={copyIban}
            class="px-2.5 py-1.5 bg-slate-50 hover:bg-slate-100 text-slate-600 text-xs font-medium flex items-center gap-1 transition-colors shrink-0"
          >
            {#if copied}
              <Check class="w-3.5 h-3.5 text-emerald-600" />
              <span>Skopiowano</span>
            {:else}
              <Copy class="w-3.5 h-3.5" />
              <span>Kopiuj</span>
            {/if}
          </button>
        </div>
      </div>

      <div class="mt-4 pt-3 border-t border-slate-200 flex items-center justify-between text-[11px] text-slate-500">
        <span>Właściciel: <strong class="text-slate-800">{auth.user?.name} {auth.user?.surname}</strong></span>
        <span>Waluta: <strong>PLN</strong></span>
      </div>
    </div>

    <!-- Quick Virtual Topup Box -->
    <div class="p-6 bg-white border border-slate-200 flex flex-col justify-between">
      <div>
        <div class="flex items-center gap-2 mb-3">
          <div class="w-8 h-8 bg-emerald-100 text-emerald-600 flex items-center justify-center">
            <Plus class="w-4 h-4" />
          </div>
          <h3 class="font-bold text-sm text-slate-900">Doładowanie</h3>
        </div>
        <p class="text-xs text-slate-500 mb-3">
          Zasilenie rachunku w systemie SchoolMoney.
        </p>

        <div class="grid grid-cols-3 gap-2 mb-3">
          {#each [50, 100, 200] as p}
            <button
              type="button"
              onclick={() => (topupAmount = p)}
              class="py-1 text-xs font-semibold border {topupAmount === p ? 'bg-emerald-600 text-white border-emerald-500' : 'bg-slate-50 text-slate-600 border-slate-200 hover:border-slate-300'}"
            >
              +{p} zł
            </button>
          {/each}
        </div>

        <div class="relative mb-3">
          <input
            type="number"
            min="1"
            step="0.01"
            bind:value={topupAmount}
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 tabular-nums text-sm font-bold text-slate-900 focus:outline-none focus:border-indigo-500"
          />
          <span class="absolute right-3 top-2 text-xs font-bold text-slate-500">zł</span>
        </div>
      </div>

      <button
        onclick={handleTopup}
        class="w-full py-2.5 bg-emerald-600 hover:bg-emerald-500 text-white font-semibold text-xs transition-colors flex items-center justify-center gap-1.5"
      >
        <ArrowDownLeft class="w-4 h-4" />
        Doładuj konto
      </button>
    </div>
  </div>

  <!-- External Transfer Section -->
  <div class="p-6 bg-white border border-slate-200 space-y-4">
    <div class="flex items-center gap-3">
      <div class="w-10 h-10 bg-sky-50 border border-sky-200 text-sky-600 flex items-center justify-center">
        <Building2 class="w-5 h-5" />
      </div>
      <div>
        <h3 class="font-bold text-base text-slate-900">Przelew do banku</h3>
        <p class="text-xs text-slate-500">
          Wypłata środków na rachunek w zewnętrznym banku.
        </p>
      </div>
    </div>

    <div class="grid grid-cols-1 sm:grid-cols-3 gap-3">
      <div class="sm:col-span-2">
        <label for="ext-transfer-iban" class="block text-xs font-medium text-slate-600 mb-1">Numer konta (IBAN):</label>
        <input
          id="ext-transfer-iban"
          type="text"
          bind:value={externalIban}
          placeholder="PL..."
          class="w-full px-3 py-2 bg-slate-50 border border-slate-200 font-mono text-xs text-slate-900 focus:outline-none focus:border-sky-500"
        />
      </div>
      <div>
        <label for="ext-transfer-amt" class="block text-xs font-medium text-slate-600 mb-1">Kwota (zł):</label>
        <input
          id="ext-transfer-amt"
          type="number"
          min="1"
          step="0.01"
          bind:value={transferAmount}
          class="w-full px-3 py-2 bg-slate-50 border border-slate-200 tabular-nums text-sm font-bold text-slate-900 focus:outline-none focus:border-sky-500"
        />
      </div>
    </div>

    <div class="flex justify-end pt-2">
      <button
        onclick={handleExternalTransfer}
        class="px-5 py-2.5 bg-sky-600 hover:bg-sky-500 text-white font-semibold text-xs transition-colors flex items-center gap-1.5"
      >
        <Send class="w-3.5 h-3.5" />
        Wyślij przelew
      </button>
    </div>
  </div>

  <!-- Transaction History Table -->
  <div class="bg-white border border-slate-200 p-6 space-y-4">
    <div class="flex items-center justify-between">
      <div>
        <h3 class="text-base font-bold text-slate-900">Historia operacji</h3>
        <p class="text-xs text-slate-500">Zestawienie wpłat, wypłat, składek oraz zwrotów</p>
      </div>
      <span class="text-xs font-semibold px-2.5 py-1 bg-slate-50 text-slate-600 border border-slate-200">
        Wpisów: {walletData?.transactions?.length ?? 0}
      </span>
    </div>

    {#if loading}
      <div class="text-center py-8 text-slate-500 text-xs">Ładowanie…</div>
    {:else if !walletData?.transactions || walletData.transactions.length === 0}
      <div class="text-center py-8 text-slate-500 text-xs">Brak operacji.</div>
    {:else}
      <div class="overflow-x-auto">
        <table class="w-full text-left text-xs">
          <thead>
            <tr class="border-b border-slate-200 text-slate-500 text-[10px]">
              <th class="py-2.5 px-3">Data</th>
              <th class="py-2.5 px-3">Typ operacji</th>
              <th class="py-2.5 px-3">Opis</th>
              <th class="py-2.5 px-3">Źródło / Cel</th>
              <th class="py-2.5 px-3 text-right">Kwota</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-slate-100">
            {#each walletData.transactions as tx}
              <tr class="hover:bg-slate-100 transition-colors">
                <td class="py-3 px-3 text-slate-500 tabular-nums whitespace-nowrap">
                  {new Date(tx.created_at).toLocaleString('pl-PL')}
                </td>
                <td class="py-3 px-3 whitespace-nowrap">
                  {#if tx.type === 'topup'}
                    <span class="px-2 py-0.5 text-[10px] font-semibold bg-emerald-50 text-emerald-600 border border-emerald-200">
                      Doładowanie
                    </span>
                  {:else if tx.type === 'collection_payment'}
                    <span class="px-2 py-0.5 text-[10px] font-semibold bg-rose-50 text-rose-600 border border-rose-200">
                      Opłata zbiórki
                    </span>
                  {:else if tx.type === 'collection_refund'}
                    <span class="px-2 py-0.5 text-[10px] font-semibold bg-amber-50 text-amber-600 border border-amber-200">
                      Zwrot środków
                    </span>
                  {:else if tx.type === 'collection_withdrawal'}
                    <span class="px-2 py-0.5 text-[10px] font-semibold bg-purple-50 text-purple-600 border border-purple-200">
                      Wypłata Skarbnika
                    </span>
                  {:else if tx.type === 'collection_deposit_back'}
                    <span class="px-2 py-0.5 text-[10px] font-semibold bg-sky-50 text-sky-600 border border-sky-200">
                      Zwrot do zbiórki
                    </span>
                  {:else}
                    <span class="px-2 py-0.5 text-[10px] font-semibold bg-slate-100 text-slate-600">
                      Przelew zewn.
                    </span>
                  {/if}
                </td>
                <td class="py-3 px-3 text-slate-800 font-medium">
                  {tx.description || '-'}
                </td>
                <td class="py-3 px-3 font-mono text-[11px] text-slate-500 truncate max-w-xs">
                  {tx.destination_iban || tx.source_iban || '-'}
                </td>
                <td class="py-3 px-3 text-right tabular-nums font-bold whitespace-nowrap {tx.amount > 0 ? 'text-emerald-600' : 'text-rose-600'}">
                  {tx.amount > 0 ? `+${zl(tx.amount)}` : zl(tx.amount)}
                </td>
              </tr>
            {/each}
          </tbody>
        </table>
      </div>
    {/if}
  </div>
</div>
