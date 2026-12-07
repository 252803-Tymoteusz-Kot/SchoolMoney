<script lang="ts">
  import { api } from '../../lib/api/schoolmoney';
  import { router } from '../../lib/router.svelte';
  import type { Child } from '../../lib/types';
  import AvatarPicker from '../layout/AvatarPicker.svelte';
  import { defaultAvatar } from '../../lib/avatars';
  import { confirmDialog } from '../../lib/state/dialog.svelte';
  import { sync, onSync } from '../../lib/state/sync.svelte';
  import {
    Users,
    Plus,
    Key,
    Edit2,
    Trash2,
    AlertCircle,
    CheckCircle,
    GraduationCap,
    Clock,
    X,
    Calendar
  } from 'lucide-svelte';

  let children = $state<Child[]>([]);
  let loading = $state<boolean>(true);
  let error = $state<string | null>(null);
  let successMsg = $state<string | null>(null);

  // Modal states
  let isAddOpen = $state<boolean>(false);
  let isEditOpen = $state<boolean>(false);
  let isJoinOpen = $state<boolean>(false);

  // Form states
  let currentChildId = $state<string | null>(null);
  let firstName = $state<string>('');
  let lastName = $state<string>('');
  let birthDate = $state<string>('2016-01-01');
  let avatarUrl = $state<string>('');
  let accessCode = $state<string>('');

  $effect(() => {
    loadChildren();
  });
  // Live updates (e.g. the treasurer approved a class join request).
  onSync(() => loadChildren(true));

  async function loadChildren(silent = false) {
    if (!silent) {
      loading = true;
      error = null;
    }
    try {
      children = await api.children.list();
    } catch (e: unknown) {
      if (!silent) error = (e as Error).message || 'Nie udało się pobrać listy dzieci';
    } finally {
      loading = false;
    }
  }

  function openAddModal() {
    firstName = '';
    lastName = '';
    birthDate = '2016-01-01';
    avatarUrl = '';
    isAddOpen = true;
  }

  function openEditModal(ch: Child) {
    currentChildId = ch.id;
    firstName = ch.first_name;
    lastName = ch.last_name;
    birthDate = ch.birth_date;
    avatarUrl = ch.avatar_url || '';
    isEditOpen = true;
  }

  function openJoinModal(ch: Child) {
    currentChildId = ch.id;
    firstName = ch.first_name;
    accessCode = '';
    isJoinOpen = true;
  }

  async function handleAddChild(e: Event) {
    e.preventDefault();
    try {
      const newChild = await api.children.add({
        first_name: firstName,
        last_name: lastName,
        birth_date: birthDate,
        avatar_url: avatarUrl || defaultAvatar('child', firstName + lastName),
      });
      children = [...children, newChild];
      isAddOpen = false;
      successMsg = 'Dodano dziecko.';
      setTimeout(() => (successMsg = null), 2500);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd dodawania dziecka';
    }
  }

  async function handleUpdateChild(e: Event) {
    e.preventDefault();
    if (!currentChildId) return;
    try {
      const updated = await api.children.update(currentChildId, {
        first_name: firstName,
        last_name: lastName,
        birth_date: birthDate,
        avatar_url: avatarUrl,
      });
      children = children.map((c) => (c.id === currentChildId ? { ...c, ...updated } : c));
      isEditOpen = false;
      successMsg = 'Zapisano zmiany.';
      setTimeout(() => (successMsg = null), 2500);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd edycji dziecka';
    }
  }

  async function handleDeleteChild(id: string, name: string) {
    if (!(await confirmDialog({ title: `Usunąć dziecko: ${name}?`, message: 'Dane dziecka zostaną trwale usunięte z Twojego konta.', confirmLabel: 'Usuń', danger: true }))) return;
    try {
      await api.children.delete(id);
      children = children.filter((c) => c.id !== id);
      successMsg = 'Dziecko zostało usunięte.';
      setTimeout(() => (successMsg = null), 2500);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd usuwania dziecka';
    }
  }

  async function handleJoinClass(e: Event) {
    e.preventDefault();
    if (!currentChildId || !accessCode) return;
    try {
      const res = await api.children.joinClass(currentChildId, accessCode);
      isJoinOpen = false;
      successMsg = res.message || 'Wysłano zgłoszenie do skarbnika.';
      await loadChildren();
      sync.notify();
      setTimeout(() => (successMsg = null), 3000);
    } catch (e: unknown) {
      error = (e as Error).message || 'Nieprawidłowy kod dostępu do klasy';
    }
  }
</script>

<div class="space-y-6">
  <!-- Header -->
  <div class="flex flex-col sm:flex-row sm:items-center justify-between gap-4">
    <div>
      <button type="button" onclick={() => router.navigate('/')} class="text-sm text-slate-500 hover:text-slate-900 underline mb-2">Wróć do legitymacji</button>
      <h1 class="text-3xl font-bold text-slate-900">Dane dzieci</h1>
      <p class="text-slate-600 mt-1">
        Zarządzanie profilami dzieci, danymi osobowymi oraz przypisaniem do klas szkolnych.
      </p>
    </div>
    <button
      onclick={openAddModal}
      class="px-4 py-2.5 bg-emerald-600 hover:bg-emerald-500 text-white font-semibold text-sm transition-colors flex items-center gap-2 self-start sm:self-auto"
    >
      <Plus class="w-4 h-4" />
      Dodaj nowe dziecko
    </button>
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

  <!-- Children Grid -->
  {#if loading}
    <div class="text-center py-12 text-slate-500 text-sm">Ładowanie listy dzieci...</div>
  {:else if children.length === 0}
    <div class="p-12 text-center bg-white border border-slate-200">
      <Users class="w-12 h-12 text-slate-600 mx-auto mb-3" />
      <h3 class="text-lg font-bold text-slate-900 mb-1">Brak dodanych dzieci</h3>
      <p class="text-xs text-slate-500 max-w-sm mx-auto mb-4">
        Wprowadź dane dziecka, a następnie dołącz je do klasy za pomocą kodu dostępu.
      </p>
      <button
        onclick={openAddModal}
        class="px-4 py-2 bg-emerald-600 hover:bg-emerald-500 text-white font-semibold text-xs"
      >
        Dodaj pierwsze dziecko
      </button>
    </div>
  {:else}
    <div class="grid grid-cols-1 md:grid-cols-2 lg:grid-cols-3 gap-5">
      {#each children as ch}
        <div class="bg-white border border-slate-200 p-5 flex flex-col justify-between">
          <div>
            <!-- Top info -->
            <div class="flex items-center justify-between mb-4">
              <div class="flex items-center gap-3">
                <img
                  src={ch.avatar_url || `https://api.dicebear.com/7.x/thumbs/svg?seed=${ch.first_name}`}
                  alt="Avatar"
                  class="w-12 h-12 bg-slate-50 border border-slate-200 object-cover"
                />
                <div>
                  <h3 class="font-bold text-base text-slate-900">{ch.first_name} {ch.last_name}</h3>
                  <div class="text-xs text-slate-500 flex items-center gap-1 mt-0.5">
                    <Calendar class="w-3.5 h-3.5" />
                    Urodzony: {ch.birth_date}
                  </div>
                </div>
              </div>

              <!-- Actions -->
              <div class="flex items-center gap-1">
                <button
                  onclick={() => openEditModal(ch)}
                  title="Edytuj dane"
                  class="p-1.5 text-slate-500 hover:text-slate-900 hover:bg-slate-100"
                >
                  <Edit2 class="w-4 h-4" />
                </button>
                <button
                  onclick={() => handleDeleteChild(ch.id, `${ch.first_name} ${ch.last_name}`)}
                  title="Usuń dziecko"
                  class="p-1.5 text-slate-500 hover:text-rose-600 hover:bg-slate-100"
                >
                  <Trash2 class="w-4 h-4" />
                </button>
              </div>
            </div>

            <!-- Enrolled Classes -->
            <div class="mt-3 pt-3 border-t border-slate-200">
              <span class="text-[11px] font-semibold text-slate-500 block mb-2">
                Przypisane klasy:
              </span>
              {#if !ch.classes || ch.classes.length === 0}
                <div class="text-xs text-slate-500 italic py-1">Brak przypisania do klasy szkolnej.</div>
              {:else}
                <div class="space-y-1.5">
                  {#each ch.classes as cl}
                    <div class="flex items-center justify-between p-2 bg-slate-50 border border-slate-200 text-xs">
                      <div class="flex items-center gap-2">
                        <GraduationCap class="w-4 h-4 text-purple-600" />
                        <span class="font-semibold text-slate-800">{cl.class_name}</span>
                      </div>
                      {#if cl.status === 'approved'}
                        <span class="px-2 py-0.5 text-[10px] font-semibold bg-emerald-50 text-emerald-600 border border-emerald-200">
                          Zatwierdzone
                        </span>
                      {:else if cl.status === 'pending'}
                        <span class="px-2 py-0.5 text-[10px] font-semibold bg-amber-50 text-amber-600 border border-amber-200 flex items-center gap-1">
                          <Clock class="w-3 h-3" />
                          Oczekuje
                        </span>
                      {:else}
                        <span class="px-2 py-0.5 text-[10px] font-semibold bg-slate-100 text-slate-500">
                          {cl.status}
                        </span>
                      {/if}
                    </div>
                  {/each}
                </div>
              {/if}
            </div>
          </div>

          <!-- Bottom Button: Join Class -->
          <button
            onclick={() => openJoinModal(ch)}
            class="mt-5 w-full py-2 bg-slate-50 hover:bg-slate-100 text-slate-600 hover:text-slate-900 border border-slate-200 text-xs font-semibold flex items-center justify-center gap-1.5 transition-colors"
          >
            <Key class="w-3.5 h-3.5 text-amber-600" />
            Zapisz do klasy
          </button>
        </div>
      {/each}
    </div>
  {/if}
</div>

<!-- Modal: Add Child -->
{#if isAddOpen}
  <div class="fixed inset-0 z-50 flex items-center justify-center bg-slate-900/60 p-4">
    <div class="bg-white border border-slate-300 max-w-md w-full p-6 text-slate-900 relative border-t-4 border-t-indigo-600">
      <button onclick={() => (isAddOpen = false)} class="absolute top-4 right-4 text-slate-500 hover:text-slate-900">
        <X class="w-5 h-5" />
      </button>
      <h3 class="text-lg font-bold mb-4">Dodaj nowe dziecko</h3>
      <form onsubmit={handleAddChild} class="space-y-4 text-xs">
        <div>
          <label for="child-add-firstname" class="block font-medium text-slate-600 mb-1">Imię</label>
          <input
            id="child-add-firstname"
            type="text"
            required
            bind:value={firstName}
            placeholder="np. Jakub"
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-indigo-500"
          />
        </div>
        <div>
          <label for="child-add-lastname" class="block font-medium text-slate-600 mb-1">Nazwisko</label>
          <input
            id="child-add-lastname"
            type="text"
            required
            bind:value={lastName}
            placeholder="np. Nowak"
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-indigo-500"
          />
        </div>
        <div>
          <label for="child-add-birthdate" class="block font-medium text-slate-600 mb-1">Data urodzenia</label>
          <input
            id="child-add-birthdate"
            type="date"
            required
            bind:value={birthDate}
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-indigo-500"
          />
        </div>
        <AvatarPicker kind="child" bind:value={avatarUrl} label="Avatar dziecka" />
        <div class="flex justify-end gap-2 pt-2">
          <button
            type="button"
            onclick={() => (isAddOpen = false)}
            class="px-4 py-2 text-slate-500 hover:bg-slate-100"
          >
            Anuluj
          </button>
          <button
            type="submit"
            class="px-5 py-2 bg-emerald-600 hover:bg-emerald-500 text-white font-semibold"
          >
            Dodaj
          </button>
        </div>
      </form>
    </div>
  </div>
{/if}

<!-- Modal: Edit Child -->
{#if isEditOpen}
  <div class="fixed inset-0 z-50 flex items-center justify-center bg-slate-900/60 p-4">
    <div class="bg-white border border-slate-300 max-w-md w-full p-6 text-slate-900 relative border-t-4 border-t-indigo-600">
      <button onclick={() => (isEditOpen = false)} class="absolute top-4 right-4 text-slate-500 hover:text-slate-900">
        <X class="w-5 h-5" />
      </button>
      <h3 class="text-lg font-bold mb-4">Edytuj dane dziecka</h3>
      <form onsubmit={handleUpdateChild} class="space-y-4 text-xs">
        <div>
          <label for="child-edit-firstname" class="block font-medium text-slate-600 mb-1">Imię</label>
          <input
            id="child-edit-firstname"
            type="text"
            required
            bind:value={firstName}
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-indigo-500"
          />
        </div>
        <div>
          <label for="child-edit-lastname" class="block font-medium text-slate-600 mb-1">Nazwisko</label>
          <input
            id="child-edit-lastname"
            type="text"
            required
            bind:value={lastName}
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-indigo-500"
          />
        </div>
        <div>
          <label for="child-edit-birthdate" class="block font-medium text-slate-600 mb-1">Data urodzenia</label>
          <input
            id="child-edit-birthdate"
            type="date"
            required
            bind:value={birthDate}
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-indigo-500"
          />
        </div>
        <AvatarPicker kind="child" bind:value={avatarUrl} label="Avatar dziecka" />
        <div class="flex justify-end gap-2 pt-2">
          <button
            type="button"
            onclick={() => (isEditOpen = false)}
            class="px-4 py-2 text-slate-500 hover:bg-slate-100"
          >
            Anuluj
          </button>
          <button
            type="submit"
            class="px-5 py-2 bg-emerald-600 hover:bg-emerald-500 text-white font-semibold"
          >
            Zapisz zmiany
          </button>
        </div>
      </form>
    </div>
  </div>
{/if}

<!-- Modal: Join Class -->
{#if isJoinOpen}
  <div class="fixed inset-0 z-50 flex items-center justify-center bg-slate-900/60 p-4">
    <div class="bg-white border border-slate-300 max-w-md w-full p-6 text-slate-900 relative border-t-4 border-t-indigo-600">
      <button onclick={() => (isJoinOpen = false)} class="absolute top-4 right-4 text-slate-500 hover:text-slate-900">
        <X class="w-5 h-5" />
      </button>
      <div class="flex items-center gap-3 mb-4">
        <div class="w-10 h-10 bg-amber-100 text-amber-600 flex items-center justify-center">
          <Key class="w-5 h-5" />
        </div>
        <div>
          <h3 class="text-base font-bold">Zapisz dziecko do klasy</h3>
          <p class="text-xs text-slate-500">Dla dziecka: <span class="text-slate-900 font-semibold">{firstName}</span></p>
        </div>
      </div>
      <form onsubmit={handleJoinClass} class="space-y-4 text-xs">
        <div>
          <label for="child-join-code" class="block font-medium text-slate-600 mb-1">Kod klasy</label>
          <input
            id="child-join-code"
            type="text"
            required
            bind:value={accessCode}
            placeholder="np. KLASA3A2026"
            class="w-full px-3 py-2.5 bg-slate-50 border border-slate-200 text-sm font-mono text-amber-600 focus:outline-none focus:border-amber-500"
          />
          <p class="text-[11px] text-slate-500 mt-1">
            Kod dostaniesz od skarbnika. Dziecko pojawi się w klasie po jego zatwierdzeniu.
          </p>
        </div>
        <div class="flex justify-end gap-2 pt-2">
          <button
            type="button"
            onclick={() => (isJoinOpen = false)}
            class="px-4 py-2 text-slate-500 hover:bg-slate-100"
          >
            Anuluj
          </button>
          <button
            type="submit"
            class="px-5 py-2 bg-amber-600 hover:bg-amber-500 text-white font-semibold"
          >
            Wyślij zgłoszenie
          </button>
        </div>
      </form>
    </div>
  </div>
{/if}
