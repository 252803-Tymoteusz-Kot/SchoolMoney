<script lang="ts">
  import { zl } from '../../lib/money';
  import { auth } from '../../lib/state/auth.svelte';
  import { api } from '../../lib/api/schoolmoney';
  import { X, CheckCircle, AlertCircle, Coins } from 'lucide-svelte';

  let { isOpen, onClose }: { isOpen: boolean; onClose: () => void } = $props();

  let amount = $state<number>(100);
  let loading = $state<boolean>(false);
  let error = $state<string | null>(null);
  let successMsg = $state<string | null>(null);

  const presets = [50, 100, 150, 200, 500];

  async function handleTopup() {
    if (amount <= 0) {
      error = 'Kwota musi być większa od zera';
      return;
    }
    loading = true;
    error = null;
    successMsg = null;
    try {
      const res = await api.wallet.topup(amount);
      auth.updateBalance(res.new_balance);
      successMsg = `Doładowano konto o ${zl(amount)}.`;
      setTimeout(() => {
        onClose();
        successMsg = null;
      }, 1200);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd doładowania konta';
    } finally {
      loading = false;
    }
  }
</script>

{#if isOpen}
  <div class="fixed inset-0 z-50 flex items-center justify-center bg-slate-900/60 p-4">
    <div class="bg-white border border-slate-300 max-w-md w-full p-6 text-slate-900 relative border-t-4 border-t-indigo-600">
      <button
        onclick={onClose}
        class="absolute top-4 right-4 text-slate-500 hover:text-slate-900 p-1 hover:bg-slate-100 transition-colors"
      >
        <X class="w-5 h-5" />
      </button>

      <div class="flex items-center gap-3 mb-4">
        <div class="w-10 h-10 bg-emerald-100 text-emerald-600 flex items-center justify-center">
          <Coins class="w-6 h-6" />
        </div>
        <div>
          <h3 class="text-lg font-bold">Doładowanie konta</h3>
          <p class="text-xs text-slate-500">Zasilenie portfela w systemie</p>
        </div>
      </div>

      {#if error}
        <div class="mb-4 p-3 bg-rose-50 border border-rose-200 text-rose-600 text-sm flex items-center gap-2">
          <AlertCircle class="w-5 h-5 shrink-0" />
          <span>{error}</span>
        </div>
      {/if}

      {#if successMsg}
        <div class="mb-4 p-3 bg-emerald-50 border border-emerald-200 text-emerald-600 text-sm flex items-center gap-2">
          <CheckCircle class="w-5 h-5 shrink-0" />
          <span>{successMsg}</span>
        </div>
      {/if}

      <div class="mb-4">
        <div class="text-xs text-slate-500 mb-2">Numer rachunku użytkownika:</div>
        <div class="p-2.5 bg-slate-50 border border-slate-200 font-mono text-xs text-slate-600">
          {auth.user?.iban || 'PL--------------------------'}
        </div>
      </div>

      <div class="mb-4">
        <label for="topup-amount" class="block text-xs font-medium text-slate-600 mb-1.5">Kwota (zł):</label>
        <div class="grid grid-cols-5 gap-2 mb-3">
          {#each presets as p}
            <button
              type="button"
              onclick={() => (amount = p)}
              class="py-1.5 text-xs font-semibold border transition-colors {amount === p ? 'bg-emerald-500 text-white border-emerald-400' : 'bg-slate-50 text-slate-600 border-slate-200 hover:border-slate-300'}"
            >
              {p} zł
            </button>
          {/each}
        </div>
        <input
          id="topup-amount"
          type="number"
          step="0.01"
          min="1"
          bind:value={amount}
          class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-slate-900 tabular-nums text-lg font-bold focus:outline-none focus:border-indigo-500"
        />
      </div>

      <div class="flex items-center justify-end gap-3 mt-6">
        <button
          type="button"
          onclick={onClose}
          class="px-4 py-2 text-sm text-slate-500 hover:text-slate-900 hover:bg-slate-100 transition-colors"
        >
          Anuluj
        </button>
        <button
          type="button"
          disabled={loading}
          onclick={handleTopup}
          class="px-5 py-2 text-sm font-semibold bg-emerald-600 hover:bg-emerald-500 disabled:opacity-50 text-white transition-colors flex items-center gap-2"
        >
          {#if loading}
            <span>Chwila…</span>
          {:else}
            <span>Doładuj</span>
          {/if}
        </button>
      </div>
    </div>
  </div>
{/if}
