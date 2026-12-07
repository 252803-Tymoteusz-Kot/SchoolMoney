<script lang="ts">
  // Administrator panel: account administration only (like a Teams tenant admin).
  // The administrator has no insight into classes, treasurers, collections, reports or
  // statistics and owns no virtual or real bank account.
  import { auth } from '../../lib/state/auth.svelte';
  import { api } from '../../lib/api/schoolmoney';
  import { confirmDialog } from '../../lib/state/dialog.svelte';
  import { onSync } from '../../lib/state/sync.svelte';
  import type { AdminUser } from '../../lib/types';
  import { Lock, Unlock, AlertCircle, CheckCircle, Search, RefreshCw, MessageSquare } from 'lucide-svelte';
  import { router } from '../../lib/router.svelte';

  let users = $state<AdminUser[]>([]);
  let loading = $state<boolean>(true);
  let actionLoading = $state<string | null>(null);
  let error = $state<string | null>(null);
  let success = $state<string | null>(null);
  let userSearch = $state<string>('');
  let statusFilter = $state<'all' | 'active' | 'blocked'>('all');

  const filteredUsers = $derived.by(() => {
    const q = userSearch.trim().toLowerCase();
    return users.filter((u) => {
      if (statusFilter === 'active' && u.is_blocked) return false;
      if (statusFilter === 'blocked' && !u.is_blocked) return false;
      if (!q) return true;
      return (
        `${u.name} ${u.surname}`.toLowerCase().includes(q) ||
        u.email?.toLowerCase().includes(q) ||
        (u.phone ?? '').toLowerCase().includes(q)
      );
    });
  });

  const blockedCount = $derived(users.filter((u) => u.is_blocked).length);

  async function loadData(silent = false) {
    if (!silent) {
      loading = true;
      error = null;
    }
    try {
      users = await api.admin.getUsers();
    } catch (e: unknown) {
      if (!silent) error = (e as Error).message || 'Błąd ładowania listy użytkowników';
    } finally {
      loading = false;
    }
  }

  function roleLabel(roles: string): string {
    if (roles.includes('admin')) return 'Administrator';
    return 'Rodzic';
  }

  function formatDate(iso: string): string {
    const d = new Date(iso);
    return Number.isNaN(d.getTime()) ? iso : d.toLocaleDateString('pl-PL');
  }

  async function handleToggleBlockUser(u: AdminUser) {
    const ok = await confirmDialog({
      title: u.is_blocked ? `Odblokować konto ${u.name} ${u.surname}?` : `Zablokować konto ${u.name} ${u.surname}?`,
      message: u.is_blocked
        ? 'Użytkownik odzyska możliwość logowania do SchoolMoney.'
        : 'Użytkownik zostanie natychmiast wylogowany i nie będzie mógł się zalogować do czasu odblokowania.',
      confirmLabel: u.is_blocked ? 'Odblokuj' : 'Zablokuj',
      danger: !u.is_blocked,
    });
    if (!ok) return;
    actionLoading = u.id;
    error = null;
    try {
      const res = await api.admin.toggleBlockUser(u.id);
      users = users.map((x) => (x.id === u.id ? { ...x, is_blocked: res.is_blocked } : x));
      success = `Konto ${u.email} zostało ${res.is_blocked ? 'zablokowane' : 'odblokowane'}.`;
      setTimeout(() => (success = null), 3000);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd modyfikacji statusu użytkownika';
    } finally {
      actionLoading = null;
    }
  }

  $effect(() => {
    loadData();
  });
  // Live updates: new registrations appear without reloading the page.
  onSync(() => loadData(true));
</script>

<div>
  <div class="mb-8 flex flex-col sm:flex-row sm:items-center sm:justify-between gap-4">
    <div class="min-w-0">
      <h1 class="text-3xl font-bold text-slate-900">Panel administratora</h1>
      <p class="text-sm text-slate-500 mt-1">
        Zarządzanie kontami użytkowników platformy: wyszukiwanie, blokowanie i odblokowywanie.
      </p>
    </div>

    <button
      onclick={() => loadData()}
      class="px-4 py-2 bg-slate-50 hover:bg-slate-100 text-slate-600 hover:text-slate-900 text-sm font-semibold transition-colors flex items-center gap-2 w-fit border border-slate-200 whitespace-nowrap"
    >
      <RefreshCw class="w-4 h-4 {loading ? 'animate-spin text-indigo-600' : ''}" />
      <span>Odśwież</span>
    </button>
  </div>

  {#if error}
    <div class="mb-6 p-4 bg-rose-50 border border-rose-200 text-rose-600 text-sm flex items-center gap-3">
      <AlertCircle class="w-5 h-5 shrink-0" />
      <span>{error}</span>
    </div>
  {/if}

  {#if success}
    <div class="mb-6 p-4 bg-emerald-50 border border-emerald-200 text-emerald-600 text-sm flex items-center gap-3">
      <CheckCircle class="w-5 h-5 shrink-0" />
      <span>{success}</span>
    </div>
  {/if}

  <div class="bg-white border border-slate-200 p-6">
    <div class="flex flex-col lg:flex-row lg:items-center lg:justify-between gap-4 mb-6">
      <div class="relative flex-1 max-w-md">
        <Search class="w-4 h-4 absolute left-3 top-1/2 -translate-y-1/2 text-slate-500" />
        <input
          type="search"
          placeholder="Szukaj: imię, nazwisko, e-mail, telefon"
          bind:value={userSearch}
          class="w-full pl-9 pr-4 py-2 bg-slate-50 border border-slate-200 text-slate-900 text-sm focus:outline-none focus:border-indigo-500"
        />
      </div>
      <div class="flex items-center gap-1.5 flex-wrap">
        {#each [['all', `Wszyscy (${users.length})`], ['active', `Aktywni (${users.length - blockedCount})`], ['blocked', `Zablokowani (${blockedCount})`]] as [key, label] (key)}
          <button
            onclick={() => (statusFilter = key as typeof statusFilter)}
            class="px-3 py-1.5 text-xs font-semibold whitespace-nowrap transition-colors {statusFilter === key ? 'bg-indigo-600 text-white' : 'bg-slate-50 text-slate-500 hover:text-slate-900'}"
          >
            {label}
          </button>
        {/each}
      </div>
    </div>

    {#if loading && users.length === 0}
      <div class="text-center py-12 text-slate-500 text-sm">Ładowanie…</div>
    {:else}
      <div class="overflow-x-auto">
        <table class="w-full text-left border-collapse text-sm">
          <thead>
            <tr class="border-b border-slate-200 text-xs text-slate-500 whitespace-nowrap">
              <th class="py-3 px-3">Użytkownik</th>
              <th class="py-3 px-3">E-mail</th>
              <th class="py-3 px-3">Rola</th>
              <th class="py-3 px-3">Rejestracja</th>
              <th class="py-3 px-3 text-center">Status</th>
              <th class="py-3 px-3 text-right">Akcje</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-slate-100">
            {#each filteredUsers as u (u.id)}
              {@const isMe = u.id === auth.user?.id}
              <tr class="hover:bg-slate-100 transition-colors">
                <td class="py-3.5 px-3">
                  <div class="font-semibold text-slate-900 whitespace-nowrap">{u.name} {u.surname}{isMe ? ' (Ty)' : ''}</div>
                  {#if u.phone}
                    <div class="text-xs text-slate-500 whitespace-nowrap">{u.phone}</div>
                  {/if}
                </td>
                <td class="py-3.5 px-3 text-slate-600 font-mono text-xs whitespace-nowrap">{u.email}</td>
                <td class="py-3.5 px-3">
                  <span class="px-2 py-0.5 text-xs font-semibold bg-slate-50 text-slate-600 border border-slate-200 whitespace-nowrap">
                    {roleLabel(u.roles)}
                  </span>
                </td>
                <td class="py-3.5 px-3 text-xs text-slate-500 whitespace-nowrap">{formatDate(u.created_at)}</td>
                <td class="py-3.5 px-3 text-center">
                  {#if u.is_blocked}
                    <span class="px-2 py-0.5 text-xs font-semibold bg-rose-100 text-rose-600 border border-rose-200 whitespace-nowrap">Zablokowany</span>
                  {:else}
                    <span class="px-2 py-0.5 text-xs font-semibold bg-emerald-100 text-emerald-600 border border-emerald-200 whitespace-nowrap">Aktywny</span>
                  {/if}
                </td>
                <td class="py-3.5 px-3">
                  <div class="flex items-center justify-end gap-1.5">
                    {#if !isMe}
                      <button
                        onclick={() => router.navigate(`/chat?user_id=${u.id}`)}
                        title="Napisz wiadomość"
                        class="p-1.5 text-slate-500 hover:text-slate-900 hover:bg-slate-100"
                      >
                        <MessageSquare class="w-4 h-4" />
                      </button>
                    {/if}
                    <button
                      disabled={actionLoading === u.id || isMe}
                      onclick={() => handleToggleBlockUser(u)}
                      class="px-3 py-1.5 text-xs font-semibold transition-colors flex items-center gap-1.5 whitespace-nowrap {u.is_blocked ? 'bg-emerald-600 hover:bg-emerald-500 text-white' : 'bg-rose-600/80 hover:bg-rose-600 text-white'} disabled:opacity-30"
                    >
                      {#if u.is_blocked}
                        <Unlock class="w-3.5 h-3.5" />
                        <span>Odblokuj</span>
                      {:else}
                        <Lock class="w-3.5 h-3.5" />
                        <span>Zablokuj</span>
                      {/if}
                    </button>
                  </div>
                </td>
              </tr>
            {:else}
              <tr>
                <td colspan="6" class="py-10 text-center text-sm text-slate-500">Brak użytkowników spełniających kryteria.</td>
              </tr>
            {/each}
          </tbody>
        </table>
      </div>
    {/if}
  </div>
</div>
