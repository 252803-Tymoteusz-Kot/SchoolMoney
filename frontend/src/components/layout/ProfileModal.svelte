<script lang="ts">
  import { auth } from '../../lib/state/auth.svelte';
  import { api } from '../../lib/api/schoolmoney';
  import { X, UserCog, AlertCircle, CheckCircle } from 'lucide-svelte';
  import AvatarPicker from './AvatarPicker.svelte';

  let { isOpen, onClose }: { isOpen: boolean; onClose: () => void } = $props();

  let name = $state<string>('');
  let surname = $state<string>('');
  let phone = $state<string>('');
  let avatarUrl = $state<string>('');
  let externalIban = $state<string>('');
  let saving = $state<boolean>(false);
  let error = $state<string | null>(null);
  let saved = $state<boolean>(false);

  // Fill the form with current profile data every time the modal opens
  $effect(() => {
    if (isOpen && auth.user) {
      name = auth.user.name ?? '';
      surname = auth.user.surname ?? '';
      phone = auth.user.phone ?? '';
      avatarUrl = auth.user.avatar_url ?? '';
      externalIban = auth.user.external_iban ?? '';
      error = null;
      saved = false;
    }
  });

  async function handleSubmit(e: Event) {
    e.preventDefault();
    saving = true;
    error = null;
    try {
      const updated = await api.auth.updateMe({
        name,
        surname,
        phone,
        avatar_url: avatarUrl,
        // the administrator has no bank accounts
        ...(auth.isAdmin ? {} : { external_iban: externalIban }),
      });
      auth.setUser({ ...auth.user!, ...updated });
      saved = true;
      setTimeout(onClose, 900);
    } catch (err: unknown) {
      error = (err as Error).message || 'Nie udało się zapisać profilu';
    } finally {
      saving = false;
    }
  }

  const inputClass =
    'w-full px-3.5 py-2 bg-white border border-slate-300 text-sm text-slate-900 focus:ring-2 focus:ring-indigo-500 focus:outline-none transition';
</script>

<svelte:window onkeydown={(e) => isOpen && e.key === 'Escape' && onClose()} />

{#if isOpen}
  <div class="fixed inset-0 z-50 flex items-center justify-center p-4 bg-slate-900/60">
    <div class="relative w-full max-w-md max-h-[92vh] overflow-y-auto bg-white border border-slate-300 border-t-4 border-t-indigo-600">
      <div class="flex items-center justify-between px-6 py-4 bg-indigo-700 text-white">
        <div class="flex items-center gap-2.5">
          <div class="p-2 bg-white/10">
            <UserCog class="w-5 h-5" />
          </div>
          <div>
            <h3 class="font-semibold text-lg leading-tight">Twój profil</h3>
            <p class="text-xs text-indigo-100">{auth.user?.email}</p>
          </div>
        </div>
        <button type="button" onclick={onClose} class="text-white/80 hover:text-white p-1 hover:bg-white/10 transition">
          <X class="w-5 h-5" />
        </button>
      </div>

      <form onsubmit={handleSubmit} class="p-6 space-y-4">
        {#if error}
          <div class="p-3 bg-rose-50 border border-rose-200 text-rose-700 text-xs flex items-center gap-2">
            <AlertCircle class="w-4 h-4 shrink-0" />
            <span>{error}</span>
          </div>
        {/if}
        {#if saved}
          <div class="p-3 bg-emerald-50 border border-emerald-200 text-emerald-700 text-xs flex items-center gap-2">
            <CheckCircle class="w-4 h-4 shrink-0" />
            <span>Zapisano.</span>
          </div>
        {/if}

        <div class="grid grid-cols-2 gap-3">
          <div>
            <label for="profile-name" class="block text-sm font-medium text-slate-700 mb-1">Imię</label>
            <input id="profile-name" type="text" required bind:value={name} class={inputClass} />
          </div>
          <div>
            <label for="profile-surname" class="block text-sm font-medium text-slate-700 mb-1">Nazwisko</label>
            <input id="profile-surname" type="text" required bind:value={surname} class={inputClass} />
          </div>
        </div>
        <div>
          <label for="profile-phone" class="block text-sm font-medium text-slate-700 mb-1">Telefon</label>
          <input id="profile-phone" type="tel" bind:value={phone} class={inputClass} />
        </div>
        <AvatarPicker kind="parent" bind:value={avatarUrl} label="Avatar" />
        {#if !auth.isAdmin}
          <div>
            <label for="profile-ext-iban" class="block text-sm font-medium text-slate-700 mb-1">Twoje konto w banku</label>
            <input id="profile-ext-iban" type="text" bind:value={externalIban} placeholder="PL..." class="{inputClass} font-mono" />
          </div>
          <div class="p-3 bg-slate-50 border border-slate-200/70 text-xs flex items-center justify-between gap-3">
            <span class="text-slate-500 font-medium whitespace-nowrap">Konto w SchoolMoney:</span>
            <span class="font-mono font-semibold text-slate-800 truncate">{auth.user?.iban}</span>
          </div>
        {/if}

        <div class="flex justify-end gap-2 pt-2">
          <button type="button" onclick={onClose} class="px-4 py-2 text-sm font-semibold text-slate-600 hover:bg-slate-100 transition">
            Anuluj
          </button>
          <button
            type="submit"
            disabled={saving}
            class="px-5 py-2 bg-indigo-600 hover:bg-indigo-700 text-white text-sm font-bold disabled:opacity-50 transition"
          >
            {saving ? 'Zapisywanie...' : 'Zapisz zmiany'}
          </button>
        </div>
      </form>
    </div>
  </div>
{/if}
