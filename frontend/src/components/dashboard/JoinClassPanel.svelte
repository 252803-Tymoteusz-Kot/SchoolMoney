<script lang="ts">
  import { api } from '../../lib/api/schoolmoney';
  import { membership } from '../../lib/state/membership.svelte';
  import { defaultAvatar } from '../../lib/avatars';
  import type { Child } from '../../lib/types';
  import AvatarPicker from '../layout/AvatarPicker.svelte';
  import { KeyRound, UserPlus, School, Clock, CheckCircle, AlertCircle, XCircle } from 'lucide-svelte';

  let { children = [], onChanged }: { children?: Child[]; onChanged?: () => void } = $props();

  let mode = $state<'existing' | 'new'>('existing');
  let selectedChildId = $state<string>('');
  let accessCode = $state<string>('');

  // new child
  let firstName = $state<string>('');
  let lastName = $state<string>('');
  let birthDate = $state<string>('');
  let avatarUrl = $state<string>('');

  let busy = $state<boolean>(false);
  let error = $state<string | null>(null);
  let success = $state<string | null>(null);

  $effect(() => {
    if (children.length === 0) mode = 'new';
    if (!selectedChildId && children.length > 0) selectedChildId = children[0].id;
  });

  const memberships = $derived(
    children.flatMap((ch) => (ch.classes ?? []).map((cl) => ({ child: ch, ...cl })))
  );

  async function handleJoin(e: Event) {
    e.preventDefault();
    error = null;
    success = null;
    busy = true;
    try {
      let childId = selectedChildId;
      // Do not create a duplicate record of a child that is already registered.
      const existing =
        mode === 'new'
          ? children.find(
              (c) =>
                c.first_name.trim().toLowerCase() === firstName.trim().toLowerCase() &&
                c.last_name.trim().toLowerCase() === lastName.trim().toLowerCase() &&
                c.birth_date === birthDate
            )
          : undefined;
      if (existing) {
        childId = existing.id;
      } else if (mode === 'new') {
        const created = await api.children.add({
          first_name: firstName,
          last_name: lastName,
          birth_date: birthDate,
          avatar_url: avatarUrl || defaultAvatar('child', firstName + lastName),
        });
        childId = created.id;
      }
      const res = await api.children.joinClass(childId, accessCode.trim());
      success =
        res.status === 'approved'
          ? `${res.message ?? 'Dziecko jest już członkiem tej klasy'} (${res.class_name}) — nie wymaga ponownego zatwierdzenia.`
          : `Wysłano prośbę o dołączenie do klasy ${res.class_name}. Skarbnik musi ją zatwierdzić.`;
      accessCode = '';
      firstName = lastName = birthDate = avatarUrl = '';
      mode = 'existing';
      await membership.refresh();
      onChanged?.();
    } catch (err: unknown) {
      error = (err as Error).message || 'Nie udało się dołączyć do klasy';
    } finally {
      busy = false;
    }
  }

  const input =
    'w-full px-3.5 py-2 bg-white border border-slate-300 text-sm text-slate-900 focus:ring-2 focus:ring-indigo-500 focus:outline-none transition';
  const label = 'block text-sm font-medium text-slate-700 mb-1';
</script>

<div class="bg-white border-2 border-indigo-200/80 p-6 space-y-5">
  <div class="flex items-start gap-3">
    <div class="p-3 bg-indigo-100 text-indigo-700"><School class="w-6 h-6" /></div>
    <div>
      <h2 class="text-lg font-bold text-slate-900">Dołącz do klasy</h2>
      <p class="text-xs text-slate-500 max-w-2xl">
        Wprowadź unikalny kod dostępu klasy przekazany przez skarbnika lub wychowawcę, aby przypisać dziecko do listy uczniów.
      </p>
    </div>
  </div>

  {#if memberships.length > 0}
    <div class="space-y-2">
      {#each memberships as m (m.child.id + m.class_id)}
        <div class="flex items-center justify-between gap-3 p-3 bg-slate-50 border border-slate-200 text-xs">
          <span class="font-semibold text-slate-800">{m.child.first_name} {m.child.last_name} → {m.class_name}</span>
          {#if m.status === 'approved'}
            <span class="flex items-center gap-1 text-emerald-700 font-bold"><CheckCircle class="w-3.5 h-3.5" />Zatwierdzone</span>
          {:else if m.status === 'pending'}
            <span class="flex items-center gap-1 text-amber-700 font-bold"><Clock class="w-3.5 h-3.5" />Czeka na skarbnika</span>
          {:else}
            <span class="flex items-center gap-1 text-rose-700 font-bold"><XCircle class="w-3.5 h-3.5" />Odrzucone</span>
          {/if}
        </div>
      {/each}
    </div>
  {/if}

  {#if error}
    <div class="p-3 bg-rose-50 border border-rose-200 text-rose-700 text-xs flex items-center gap-2">
      <AlertCircle class="w-4 h-4 shrink-0" /><span>{error}</span>
    </div>
  {/if}
  {#if success}
    <div class="p-3 bg-emerald-50 border border-emerald-200 text-emerald-700 text-xs flex items-center gap-2">
      <CheckCircle class="w-4 h-4 shrink-0" /><span>{success}</span>
    </div>
  {/if}

  <form onsubmit={handleJoin} class="space-y-4">
    {#if children.length > 0}
      <div class="grid grid-cols-2 gap-1 p-1 bg-slate-100 max-w-sm">
        <button type="button" onclick={() => (mode = 'existing')}
          class="py-2 text-xs font-bold transition {mode === 'existing' ? 'bg-white text-indigo-700' : 'text-slate-500 hover:text-slate-800'}">
          Moje dziecko
        </button>
        <button type="button" onclick={() => (mode = 'new')}
          class="py-2 text-xs font-bold transition {mode === 'new' ? 'bg-white text-indigo-700' : 'text-slate-500 hover:text-slate-800'}">
          Dodaj nowe dziecko
        </button>
      </div>
    {/if}

    {#if mode === 'existing' && children.length > 0}
      <div>
        <label for="join-child" class={label}>Dziecko</label>
        <select id="join-child" bind:value={selectedChildId} class={input}>
          {#each children as ch (ch.id)}
            <option value={ch.id}>{ch.first_name} {ch.last_name}</option>
          {/each}
        </select>
      </div>
    {:else}
      <div class="grid grid-cols-1 sm:grid-cols-3 gap-3">
        <div>
          <label for="join-first" class={label}>Imię dziecka</label>
          <input id="join-first" required bind:value={firstName} class={input} />
        </div>
        <div>
          <label for="join-last" class={label}>Nazwisko</label>
          <input id="join-last" required bind:value={lastName} class={input} />
        </div>
        <div>
          <label for="join-birth" class={label}>Data urodzenia</label>
          <input id="join-birth" type="date" required bind:value={birthDate} class={input} />
        </div>
      </div>
      <AvatarPicker kind="child" bind:value={avatarUrl} label="Avatar dziecka" />
    {/if}

    <div class="flex flex-col sm:flex-row gap-3 sm:items-end">
      <div class="flex-1">
        <label for="join-code" class={label}>Kod klasy</label>
        <div class="relative">
          <input id="join-code" required bind:value={accessCode} placeholder="np. KLASA3A2026" class="{input} pl-10 font-mono" />
          <KeyRound class="w-4 h-4 text-slate-400 absolute left-3.5 top-1/2 -translate-y-1/2" />
        </div>
      </div>
      <button type="submit" disabled={busy}
        class="px-5 py-2.5 bg-indigo-600 hover:bg-indigo-700 text-white text-sm font-bold flex items-center justify-center gap-2 disabled:opacity-50 transition">
        <UserPlus class="w-4 h-4" />
        {busy ? 'Wysyłanie...' : 'Dołącz do klasy'}
      </button>
    </div>
  </form>
</div>
