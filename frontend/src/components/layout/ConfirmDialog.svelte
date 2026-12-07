<script lang="ts">
  // Application-styled replacement for window.confirm(); driven by lib/state/dialog.svelte.ts.
  import { dialog } from '../../lib/state/dialog.svelte';
  import { AlertTriangle, HelpCircle, X } from 'lucide-svelte';

  let confirmButton = $state<HTMLButtonElement | null>(null);

  $effect(() => {
    if (dialog.current && confirmButton) confirmButton.focus();
  });

  function onKeydown(e: KeyboardEvent) {
    if (!dialog.current) return;
    if (e.key === 'Escape') {
      e.preventDefault();
      dialog.close(false);
    }
  }
</script>

<svelte:window onkeydown={onKeydown} />

{#if dialog.current}
  {@const d = dialog.current}
  <div
    class="fixed inset-0 z-[60] flex items-center justify-center bg-slate-900/60 p-4"
    role="presentation"
    onclick={(e) => e.target === e.currentTarget && dialog.close(false)}
  >
    <div
      class="bg-white border border-slate-300 max-w-md w-full text-slate-900 relative border-t-4 {d.danger ? 'border-t-rose-600' : 'border-t-indigo-600'}"
      role="alertdialog"
      aria-modal="true"
      aria-labelledby="confirm-dialog-title"
      aria-describedby={d.message ? 'confirm-dialog-message' : undefined}
    >
      <button
        type="button"
        onclick={() => dialog.close(false)}
        aria-label="Zamknij"
        class="absolute top-4 right-4 text-slate-500 hover:text-slate-900 p-1 hover:bg-slate-100"
      >
        <X class="w-5 h-5" />
      </button>

      <div class="p-6 flex gap-4">
        <div class="w-11 h-11 shrink-0 flex items-center justify-center {d.danger ? 'bg-rose-50 text-rose-600' : 'bg-indigo-50 text-indigo-600'}">
          {#if d.danger}<AlertTriangle class="w-5 h-5" />{:else}<HelpCircle class="w-5 h-5" />{/if}
        </div>
        <div class="pr-6">
          <h3 id="confirm-dialog-title" class="text-lg font-bold leading-snug">{d.title}</h3>
          {#if d.message}
            <p id="confirm-dialog-message" class="text-sm text-slate-600 mt-1.5 leading-relaxed">{d.message}</p>
          {/if}
        </div>
      </div>

      <div class="flex justify-end gap-2 px-6 py-4 bg-slate-50 border-t border-slate-200">
        <button
          type="button"
          onclick={() => dialog.close(false)}
          class="px-4 py-2 text-sm font-semibold text-slate-600 hover:bg-slate-100 transition whitespace-nowrap"
        >
          {d.cancelLabel ?? 'Anuluj'}
        </button>
        <button
          bind:this={confirmButton}
          type="button"
          onclick={() => dialog.close(true)}
          class="px-5 py-2 text-white text-sm font-bold transition whitespace-nowrap {d.danger ? 'bg-rose-600 hover:bg-rose-700' : 'bg-indigo-600 hover:bg-indigo-700'}"
        >
          {d.confirmLabel ?? 'Potwierdź'}
        </button>
      </div>
    </div>
  </div>
{/if}
