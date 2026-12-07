<script lang="ts">
  // Classes work like teams: every parent can create a class, becomes its owner and either
  // takes the treasurer role right away or appoints another parent of the class later.
  import { router } from '../../lib/router.svelte';
  import { api } from '../../lib/api/schoolmoney';
  import { auth } from '../../lib/state/auth.svelte';
  import { confirmDialog } from '../../lib/state/dialog.svelte';
  import { sync, onSync } from '../../lib/state/sync.svelte';
  import type { SchoolClass, ClassChild } from '../../lib/types';
  import {
    GraduationCap,
    Check,
    X,
    UserCheck,
    UserX,
    MessageSquare,
    Copy,
    AlertCircle,
    CheckCircle,
    Edit2,
    Clock,
    Users,
    Plus,
    Crown,
    Search,
    Wallet
  } from 'lucide-svelte';

  let classes = $state<SchoolClass[]>([]);
  let selectedClass = $state<SchoolClass | null>(null);
  let children = $state<ClassChild[]>([]);
  let loading = $state<boolean>(true);
  let loadingChildren = $state<boolean>(false);
  let error = $state<string | null>(null);
  let successMsg = $state<string | null>(null);
  let copied = $state<boolean>(false);
  let busy = $state<boolean>(false);

  // Modals
  let isEditOpen = $state<boolean>(false);
  let isCreateOpen = $state<boolean>(false);
  let isTreasurerOpen = $state<boolean>(false);

  // Edit / create form
  let formName = $state<string>('');
  let formSchool = $state<string>('');
  let formDesc = $state<string>('');
  let formCode = $state<string>('');
  let becomeTreasurer = $state<boolean>(true);

  // Treasurer picker
  let treasurerSearch = $state<string>('');
  let treasurerChoice = $state<string>('');

  const canManage = $derived(Boolean(selectedClass && (selectedClass.is_treasurer || selectedClass.is_owner)));

  /** Owner + parents of approved children: the people that can be appointed treasurer. */
  const treasurerCandidates = $derived.by(() => {
    if (!selectedClass) return [] as { id: string; name: string; detail: string }[];
    const map = new Map<string, { id: string; name: string; detail: string }>();
    if (selectedClass.is_owner && auth.user) {
      map.set(auth.user.id, {
        id: auth.user.id,
        name: `${auth.user.name} ${auth.user.surname}`,
        detail: 'Ty (założyciel klasy)',
      });
    }
    for (const ch of children) {
      if (ch.status !== 'approved') continue;
      const prev = map.get(ch.parent_id);
      const kid = `${ch.first_name} ${ch.last_name}`;
      if (prev) {
        if (!prev.detail.startsWith('Ty')) prev.detail += `, ${kid}`;
      } else {
        map.set(ch.parent_id, { id: ch.parent_id, name: ch.parent_name, detail: `${ch.parent_email} · rodzic: ${kid}` });
      }
    }
    return [...map.values()].sort((a, b) => a.name.localeCompare(b.name, 'pl'));
  });

  const filteredCandidates = $derived.by(() => {
    const q = treasurerSearch.trim().toLowerCase();
    if (!q) return treasurerCandidates;
    return treasurerCandidates.filter((c) => c.name.toLowerCase().includes(q) || c.detail.toLowerCase().includes(q));
  });

  $effect(() => {
    loadClasses();
  });
  // Live updates: new join requests, treasurer changes made by the class owner...
  onSync(() => loadClasses(true));

  async function loadClasses(silent = false) {
    if (!silent) {
      loading = true;
      error = null;
    }
    try {
      classes = await api.classes.list();
      const keep = selectedClass ? classes.find((c) => c.id === selectedClass!.id) : undefined;
      if (keep) {
        selectedClass = keep;
        await loadChildren(keep.id, true);
      } else if (classes.length > 0) {
        await selectClass(classes[0]);
      } else {
        selectedClass = null;
        children = [];
      }
    } catch (e: unknown) {
      if (!silent) error = (e as Error).message || 'Błąd pobierania klas';
    } finally {
      loading = false;
    }
  }

  async function loadChildren(classId: string, silent = false) {
    if (!silent) loadingChildren = true;
    try {
      const list = await api.classes.getChildren(classId);
      if (selectedClass?.id === classId) children = list;
    } catch (e: unknown) {
      if (!silent) error = (e as Error).message || 'Błąd pobierania listy dzieci w klasie';
    } finally {
      loadingChildren = false;
    }
  }

  async function selectClass(cl: SchoolClass) {
    selectedClass = cl;
    children = [];
    await loadChildren(cl.id);
  }

  function flash(msg: string, ms = 2500) {
    successMsg = msg;
    setTimeout(() => (successMsg = null), ms);
  }

  function copyCode(code: string) {
    navigator.clipboard.writeText(code);
    copied = true;
    setTimeout(() => (copied = false), 2000);
  }

  function openCreateModal() {
    formName = '';
    formSchool = '';
    formDesc = '';
    formCode = '';
    becomeTreasurer = true;
    error = null;
    isCreateOpen = true;
  }

  function openEditModal() {
    if (!selectedClass) return;
    formName = selectedClass.name;
    formSchool = selectedClass.school_name || '';
    formDesc = selectedClass.description || '';
    formCode = selectedClass.access_code;
    isEditOpen = true;
  }

  function openTreasurerModal() {
    treasurerSearch = '';
    treasurerChoice = selectedClass?.treasurer_id || '';
    isTreasurerOpen = true;
  }

  async function handleCreateClass(e: Event) {
    e.preventDefault();
    if (!formName.trim() || busy) return;
    busy = true;
    error = null;
    try {
      const created = await api.classes.create({
        name: formName.trim(),
        school_name: formSchool.trim(),
        description: formDesc.trim(),
        access_code: formCode.trim() || undefined,
        become_treasurer: becomeTreasurer,
      });
      isCreateOpen = false;
      flash(
        becomeTreasurer
          ? `Utworzono klasę „${created.name}”. Jesteś jej skarbnikiem — możesz tworzyć zbiórki.`
          : `Utworzono klasę „${created.name}”. Wyznacz skarbnika, gdy rodzice dołączą do klasy.`,
        4500
      );
      selectedClass = created;
      await loadClasses(true);
      sync.notify();
    } catch (err: unknown) {
      error = (err as Error).message || 'Nie udało się utworzyć klasy';
    } finally {
      busy = false;
    }
  }

  async function handleUpdateClass(e: Event) {
    e.preventDefault();
    if (!selectedClass || busy) return;
    busy = true;
    try {
      const updated = await api.classes.update(selectedClass.id, {
        name: formName,
        school_name: formSchool,
        description: formDesc,
        access_code: formCode,
      });
      classes = classes.map((c) => (c.id === updated.id ? updated : c));
      selectedClass = updated;
      isEditOpen = false;
      flash('Zapisano zmiany.');
      sync.notify();
    } catch (err: unknown) {
      error = (err as Error).message || 'Błąd edycji klasy';
    } finally {
      busy = false;
    }
  }

  async function handleSetTreasurer() {
    if (!selectedClass || !treasurerChoice || busy) return;
    const person = treasurerCandidates.find((c) => c.id === treasurerChoice);
    if (selectedClass.treasurer_id && treasurerChoice !== selectedClass.treasurer_id) {
      const ok = await confirmDialog({
        title: 'Zmienić skarbnika klasy?',
        message: `${person?.name ?? 'Wybrana osoba'} przejmie rolę skarbnika oraz wszystkie otwarte zbiórki klasy ${selectedClass.name}.`,
        confirmLabel: 'Zmień skarbnika',
      });
      if (!ok) return;
    }
    busy = true;
    try {
      const updated = await api.classes.setTreasurer(selectedClass.id, treasurerChoice);
      selectedClass = updated;
      classes = classes.map((c) => (c.id === updated.id ? updated : c));
      isTreasurerOpen = false;
      flash(`Skarbnikiem klasy jest teraz: ${updated.treasurer_name || person?.name}.`, 3500);
      sync.notify();
    } catch (err: unknown) {
      error = (err as Error).message || 'Nie udało się wyznaczyć skarbnika';
    } finally {
      busy = false;
    }
  }

  async function handleApproveChild(childId: string) {
    if (!selectedClass) return;
    try {
      await api.classes.approveChild(selectedClass.id, childId);
      children = children.map((ch) => (ch.child_id === childId ? { ...ch, status: 'approved' } : ch));
      flash('Dziecko zatwierdzone.', 2000);
      sync.notify();
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd zatwierdzania dziecka';
    }
  }

  async function handleRejectChild(childId: string) {
    if (!selectedClass) return;
    const ok = await confirmDialog({
      title: 'Odrzucić zgłoszenie?',
      message: 'Dziecko nie zostanie zapisane do klasy. Rodzic może później ponownie wysłać zgłoszenie kodem dostępu.',
      confirmLabel: 'Odrzuć',
      danger: true,
    });
    if (!ok) return;
    try {
      await api.classes.rejectChild(selectedClass.id, childId);
      children = children.filter((ch) => ch.child_id !== childId);
      flash('Zgłoszenie odrzucone.', 2000);
      sync.notify();
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd odrzucania dziecka';
    }
  }

  async function handleUnenrollChild(childId: string, name: string) {
    if (!selectedClass) return;
    const ok = await confirmDialog({
      title: `Wypisać ${name} z klasy?`,
      message: 'Dziecko zniknie z listy klasy i nie będzie uwzględniane w nowych zbiórkach.',
      confirmLabel: 'Wypisz',
      danger: true,
    });
    if (!ok) return;
    try {
      await api.classes.unenrollChild(selectedClass.id, childId);
      children = children.filter((ch) => ch.child_id !== childId);
      flash('Wypisano dziecko z klasy.', 2000);
      sync.notify();
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd wypisywania dziecka';
    }
  }

  const inputClass =
    'w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-purple-500';
</script>

<div class="space-y-6">
  <!-- Header -->
  <div class="flex flex-col sm:flex-row sm:items-center justify-between gap-4">
    <div class="min-w-0">
      <h1 class="text-3xl font-bold text-slate-900">Klasy</h1>
      <p class="text-xs text-slate-500 mt-1">
        Załóż klasę, zaproś rodziców kodem dostępu i wyznacz skarbnika, który poprowadzi zbiórki.
      </p>
    </div>
    <button
      onclick={openCreateModal}
      class="px-4 py-2.5 bg-indigo-600 hover:bg-indigo-700 text-white font-semibold text-sm transition-colors flex items-center gap-2 self-start sm:self-auto whitespace-nowrap shrink-0"
    >
      <Plus class="w-4 h-4" />
      Załóż klasę
    </button>
  </div>

  {#if error}
    <div class="p-3.5 bg-rose-50 border border-rose-200 text-rose-600 text-xs flex items-center gap-2">
      <AlertCircle class="w-4 h-4 shrink-0" />
      <span class="flex-1">{error}</span>
      <button onclick={() => (error = null)} aria-label="Zamknij" class="text-rose-600 hover:text-rose-800"><X class="w-4 h-4" /></button>
    </div>
  {/if}

  {#if successMsg}
    <div class="p-3.5 bg-emerald-50 border border-emerald-200 text-emerald-600 text-xs flex items-center gap-2">
      <CheckCircle class="w-4 h-4 shrink-0" />
      <span>{successMsg}</span>
    </div>
  {/if}

  {#if loading}
    <div class="text-center py-12 text-slate-500 text-sm">Ładowanie klas...</div>
  {:else if classes.length === 0}
    <div class="p-12 text-center bg-white border border-slate-200">
      <GraduationCap class="w-12 h-12 text-slate-600 mx-auto mb-3" />
      <h3 class="text-lg font-bold text-slate-900 mb-1">Nie należysz jeszcze do żadnej klasy</h3>
      <p class="text-xs text-slate-500 max-w-md mx-auto mb-5">
        Załóż własną klasę i zostań jej skarbnikiem (lub wyznacz innego rodzica), albo dołącz do istniejącej klasy kodem
        dostępu na stronie głównej.
      </p>
      <div class="flex flex-wrap justify-center gap-2">
        <button onclick={openCreateModal} class="px-4 py-2 bg-indigo-600 hover:bg-indigo-700 text-white font-semibold text-xs whitespace-nowrap">
          Załóż klasę
        </button>
        <button onclick={() => router.navigate('/')} class="px-4 py-2 border border-slate-300 hover:bg-slate-100 text-slate-700 font-semibold text-xs whitespace-nowrap">
          Dołącz kodem dostępu
        </button>
      </div>
    </div>
  {:else}
    <!-- Two column layout: Class tabs on left / Selected class details on right -->
    <div class="grid grid-cols-1 lg:grid-cols-3 gap-6">
      <!-- Classes List Sidebar -->
      <div class="space-y-3 min-w-0">
        <span class="text-xs font-semibold text-slate-500 block px-1">
          Twoje klasy ({classes.length})
        </span>
        {#each classes as cl (cl.id)}
          <button
            type="button"
            onclick={() => selectClass(cl)}
            class="w-full text-left p-4 border transition-colors cursor-pointer flex flex-col justify-between {selectedClass?.id === cl.id ? 'bg-slate-50 border-purple-500/60' : 'bg-white border-slate-200 hover:border-slate-300'}"
          >
            <div class="flex items-start justify-between gap-2 mb-2 min-w-0">
              <h3 class="font-bold text-sm text-slate-900 truncate">{cl.name}</h3>
              <div class="flex gap-1 shrink-0">
                {#if cl.is_owner}
                  <span class="px-2 py-0.5 text-[10px] font-semibold bg-indigo-50 text-indigo-700 border border-indigo-200 whitespace-nowrap">Założyciel</span>
                {/if}
                {#if cl.is_treasurer}
                  <span class="px-2 py-0.5 text-[10px] font-semibold bg-amber-100 text-amber-700 border border-amber-200 whitespace-nowrap">Skarbnik</span>
                {/if}
              </div>
            </div>
            <div class="text-xs text-slate-500 truncate mb-3">{cl.school_name || 'Brak nazwy szkoły'}</div>
            <div class="flex items-center justify-between gap-2 text-[11px] text-slate-500 pt-2 border-t border-slate-200 whitespace-nowrap">
              <div class="flex items-center gap-1">
                <Users class="w-3.5 h-3.5 text-purple-600" />
                <span>{cl.approved_children_count ?? 0} dzieci</span>
              </div>
              {#if (cl.pending_children_count ?? 0) > 0}
                <span class="text-amber-600 font-semibold flex items-center gap-1">
                  <Clock class="w-3 h-3" />
                  {cl.pending_children_count} oczekuje
                </span>
              {:else if !cl.treasurer_id}
                <span class="text-rose-600 font-semibold">Brak skarbnika</span>
              {/if}
            </div>
          </button>
        {/each}
      </div>

      <!-- Main Selected Class Panel -->
      {#if selectedClass}
        <div class="lg:col-span-2 space-y-5 min-w-0">
          <!-- Class Header Card -->
          <div class="p-6 bg-white border border-slate-200 space-y-4">
            <div class="flex flex-col sm:flex-row sm:items-center justify-between gap-3">
              <div class="min-w-0">
                <div class="flex items-center gap-2 min-w-0">
                  <h2 class="text-xl font-bold text-slate-900 truncate">{selectedClass.name}</h2>
                  {#if canManage}
                    <button
                      onclick={openEditModal}
                      title="Edytuj klasę"
                      class="p-1 text-slate-500 hover:text-slate-900 hover:bg-slate-100 shrink-0"
                    >
                      <Edit2 class="w-4 h-4" />
                    </button>
                  {/if}
                </div>
                <div class="text-xs text-slate-500 mt-0.5 truncate">{selectedClass.school_name}</div>
              </div>

              <button
                onclick={() => router.navigate(`/chat?class_id=${selectedClass?.id}`)}
                class="px-3.5 py-1.5 bg-slate-50 hover:bg-slate-100 text-slate-800 border border-slate-200 text-xs font-semibold flex items-center gap-1.5 self-start sm:self-auto whitespace-nowrap shrink-0"
              >
                <MessageSquare class="w-3.5 h-3.5 text-emerald-600" />
                Otwórz czat klasy
              </button>
            </div>

            <!-- Roles: owner & treasurer -->
            <div class="grid grid-cols-1 sm:grid-cols-2 gap-3">
              <div class="p-3.5 bg-slate-50 border border-slate-200 flex items-center gap-3 min-w-0">
                <Crown class="w-4 h-4 text-indigo-600 shrink-0" />
                <div class="min-w-0">
                  <span class="text-[11px] text-slate-500 block">Założyciel klasy</span>
                  <span class="text-sm font-semibold text-slate-900 block truncate">
                    {selectedClass.is_owner ? 'Ty' : selectedClass.owner_name || '—'}
                  </span>
                </div>
              </div>
              <div class="p-3.5 bg-slate-50 border border-slate-200 flex items-center justify-between gap-3 min-w-0">
                <div class="flex items-center gap-3 min-w-0">
                  <Wallet class="w-4 h-4 text-amber-600 shrink-0" />
                  <div class="min-w-0">
                    <span class="text-[11px] text-slate-500 block">Skarbnik</span>
                    <span class="text-sm font-semibold block truncate {selectedClass.treasurer_id ? 'text-slate-900' : 'text-rose-600'}">
                      {#if !selectedClass.treasurer_id}
                        Nie wyznaczono
                      {:else if selectedClass.is_treasurer}
                        Ty
                      {:else}
                        {selectedClass.treasurer_name}
                      {/if}
                    </span>
                  </div>
                </div>
                {#if selectedClass.is_owner}
                  <button
                    onclick={openTreasurerModal}
                    class="px-2.5 py-1.5 bg-white hover:bg-slate-100 border border-slate-300 text-xs font-semibold text-slate-800 whitespace-nowrap shrink-0"
                  >
                    {selectedClass.treasurer_id ? 'Zmień' : 'Wyznacz'}
                  </button>
                {/if}
              </div>
            </div>

            <!-- Access Code Banner -->
            <div class="p-4 bg-amber-50 border border-amber-200 flex flex-col sm:flex-row sm:items-center justify-between gap-3">
              <div class="min-w-0">
                <span class="text-[11px] font-semibold text-amber-700 block mb-0.5">Kod klasy dla rodziców:</span>
                <span class="font-mono text-base font-bold text-slate-900 break-all">{selectedClass.access_code}</span>
              </div>
              <button
                onclick={() => copyCode(selectedClass!.access_code)}
                class="px-3 py-1.5 bg-amber-100 hover:bg-amber-200 text-amber-700 text-xs font-semibold flex items-center gap-1.5 self-start sm:self-auto transition-colors whitespace-nowrap shrink-0"
              >
                {#if copied}
                  <Check class="w-3.5 h-3.5 text-emerald-600" />
                  <span>Skopiowano!</span>
                {:else}
                  <Copy class="w-3.5 h-3.5" />
                  <span>Kopiuj kod</span>
                {/if}
              </button>
            </div>

            {#if selectedClass.description}
              <p class="text-xs text-slate-600 leading-relaxed bg-slate-50 p-3 border border-slate-200">
                {selectedClass.description}
              </p>
            {/if}
          </div>

          <!-- Children Enrolled in Class -->
          <div class="bg-white border border-slate-200 p-6 space-y-4">
            <div class="flex items-center justify-between gap-3">
              <div class="min-w-0">
                <h3 class="text-base font-bold text-slate-900">Dzieci w klasie</h3>
                <p class="text-xs text-slate-500">Zapisane i czekające na zatwierdzenie</p>
              </div>
              <span class="text-xs font-semibold px-2.5 py-1 bg-slate-50 text-slate-600 border border-slate-200 whitespace-nowrap shrink-0">
                Razem: {children.length}
              </span>
            </div>

            {#if loadingChildren}
              <div class="text-center py-8 text-slate-500 text-xs">Ładowanie…</div>
            {:else if children.length === 0}
              <div class="text-center py-8 text-slate-500 text-xs">
                Nikt nie jest jeszcze zapisany. Przekaż rodzicom kod klasy.
              </div>
            {:else}
              <div class="space-y-2.5">
                {#each children as ch (ch.child_id)}
                  <div class="p-3.5 bg-slate-50 border border-slate-200 flex flex-col sm:flex-row sm:items-center justify-between gap-3">
                    <div class="flex items-center gap-3 min-w-0">
                      <img
                        src={ch.avatar_url || `https://api.dicebear.com/7.x/thumbs/svg?seed=${ch.first_name}`}
                        alt="Avatar"
                        class="w-10 h-10 bg-slate-100 object-cover shrink-0"
                      />
                      <div class="min-w-0">
                        <div class="font-bold text-sm text-slate-900 flex items-center gap-2 min-w-0">
                          <span class="truncate">{ch.first_name} {ch.last_name}</span>
                          {#if ch.status === 'approved'}
                            <span class="px-2 py-0.5 text-[10px] font-semibold bg-emerald-50 text-emerald-600 border border-emerald-200 whitespace-nowrap">Zatwierdzony</span>
                          {:else if ch.status === 'pending'}
                            <span class="px-2 py-0.5 text-[10px] font-semibold bg-amber-50 text-amber-600 border border-amber-200 flex items-center gap-1 whitespace-nowrap">
                              <Clock class="w-3 h-3" />
                              Oczekuje
                            </span>
                          {/if}
                        </div>
                        <div class="text-xs text-slate-500 mt-0.5 truncate">
                          Rodzic: <span class="text-slate-600 font-medium">{ch.parent_name}</span>
                          {#if ch.parent_id === selectedClass.treasurer_id}<span class="text-amber-700 font-semibold"> (skarbnik)</span>{/if}
                          ({ch.parent_email}{ch.parent_phone ? `, ${ch.parent_phone}` : ''})
                        </div>
                      </div>
                    </div>

                    <!-- Actions for the treasurer / class owner -->
                    <div class="flex items-center gap-2 self-end sm:self-auto shrink-0">
                      {#if canManage && ch.status === 'pending'}
                        <button
                          onclick={() => handleApproveChild(ch.child_id)}
                          class="px-2.5 py-1.5 bg-emerald-600 hover:bg-emerald-500 text-white text-xs font-semibold flex items-center gap-1 whitespace-nowrap"
                        >
                          <UserCheck class="w-3.5 h-3.5" />
                          Zatwierdź
                        </button>
                        <button
                          onclick={() => handleRejectChild(ch.child_id)}
                          class="px-2.5 py-1.5 bg-slate-100 hover:bg-rose-600 text-slate-800 hover:text-white text-xs font-semibold flex items-center gap-1 whitespace-nowrap"
                        >
                          <UserX class="w-3.5 h-3.5" />
                          Odrzuć
                        </button>
                      {:else if canManage}
                        <button
                          onclick={() => handleUnenrollChild(ch.child_id, `${ch.first_name} ${ch.last_name}`)}
                          class="px-2.5 py-1 text-slate-500 hover:text-rose-600 hover:bg-slate-100 text-xs transition-colors whitespace-nowrap"
                        >
                          Wypisz
                        </button>
                      {/if}
                    </div>
                  </div>
                {/each}
              </div>
            {/if}
          </div>
        </div>
      {/if}
    </div>
  {/if}
</div>

<!-- Modal: Create Class -->
{#if isCreateOpen}
  <div class="fixed inset-0 z-50 flex items-center justify-center bg-slate-900/60 p-4">
    <div class="bg-white border border-slate-300 max-w-md w-full p-6 text-slate-900 relative border-t-4 border-t-indigo-600 max-h-[92vh] overflow-y-auto">
      <button onclick={() => (isCreateOpen = false)} aria-label="Zamknij" class="absolute top-4 right-4 text-slate-500 hover:text-slate-900">
        <X class="w-5 h-5" />
      </button>
      <h3 class="text-lg font-bold mb-1">Załóż klasę</h3>
      <p class="text-xs text-slate-500 mb-4">Zostaniesz założycielem klasy. Rodzice dołączą do niej kodem dostępu.</p>
      <form onsubmit={handleCreateClass} class="space-y-4 text-xs">
        <div>
          <label for="class-new-name" class="block font-medium text-slate-600 mb-1">Nazwa klasy</label>
          <input id="class-new-name" type="text" required bind:value={formName} placeholder="np. Klasa 2C" class={inputClass} />
        </div>
        <div>
          <label for="class-new-school" class="block font-medium text-slate-600 mb-1">Szkoła</label>
          <input id="class-new-school" type="text" bind:value={formSchool} placeholder="np. Szkoła Podstawowa nr 5" class={inputClass} />
        </div>
        <div>
          <label for="class-new-desc" class="block font-medium text-slate-600 mb-1">Opis (opcjonalnie)</label>
          <textarea id="class-new-desc" bind:value={formDesc} rows="2" class={inputClass}></textarea>
        </div>
        <div>
          <label for="class-new-code" class="block font-medium text-slate-600 mb-1">Kod dostępu (opcjonalnie)</label>
          <input id="class-new-code" type="text" bind:value={formCode} placeholder="wygenerujemy automatycznie" class="{inputClass} font-mono uppercase" />
        </div>
        <label class="flex items-start gap-2.5 p-3 bg-amber-50 border border-amber-200 cursor-pointer">
          <input type="checkbox" bind:checked={becomeTreasurer} class="mt-0.5 accent-amber-600" />
          <span>
            <span class="block text-sm font-semibold text-slate-900">Zostanę skarbnikiem tej klasy</span>
            <span class="block text-slate-600 mt-0.5">
              Skarbnik tworzy zbiórki i rozlicza wydatki. Jeśli odznaczysz, wyznaczysz skarbnika później spośród rodziców zapisanych dzieci.
            </span>
          </span>
        </label>
        <div class="flex justify-end gap-2 pt-2">
          <button type="button" onclick={() => (isCreateOpen = false)} class="px-4 py-2 text-slate-500 hover:bg-slate-100 whitespace-nowrap">Anuluj</button>
          <button type="submit" disabled={busy} class="px-5 py-2 bg-indigo-600 hover:bg-indigo-700 text-white font-semibold disabled:opacity-50 whitespace-nowrap">
            {busy ? 'Tworzenie…' : 'Załóż klasę'}
          </button>
        </div>
      </form>
    </div>
  </div>
{/if}

<!-- Modal: Appoint treasurer -->
{#if isTreasurerOpen && selectedClass}
  <div class="fixed inset-0 z-50 flex items-center justify-center bg-slate-900/60 p-4">
    <div class="bg-white border border-slate-300 max-w-md w-full p-6 text-slate-900 relative border-t-4 border-t-amber-600 max-h-[92vh] flex flex-col">
      <button onclick={() => (isTreasurerOpen = false)} aria-label="Zamknij" class="absolute top-4 right-4 text-slate-500 hover:text-slate-900">
        <X class="w-5 h-5" />
      </button>
      <h3 class="text-lg font-bold mb-1 pr-8">Skarbnik klasy {selectedClass.name}</h3>
      <p class="text-xs text-slate-500 mb-4">
        Możesz nadać rolę skarbnika sobie albo rodzicowi dziecka zatwierdzonego w tej klasie.
      </p>
      <div class="relative mb-3">
        <Search class="w-4 h-4 absolute left-3 top-1/2 -translate-y-1/2 text-slate-500" />
        <input
          type="search"
          bind:value={treasurerSearch}
          placeholder="Szukaj: imię, nazwisko, e-mail, dziecko"
          class="w-full pl-9 pr-3 py-2 bg-slate-50 border border-slate-200 text-sm focus:outline-none focus:border-indigo-500"
        />
      </div>
      <div class="flex-1 overflow-y-auto space-y-1.5 min-h-[120px]">
        {#each filteredCandidates as c (c.id)}
          <button
            type="button"
            onclick={() => (treasurerChoice = c.id)}
            class="w-full text-left p-3 border flex items-center justify-between gap-3 transition-colors {treasurerChoice === c.id ? 'border-amber-500 bg-amber-50' : 'border-slate-200 hover:bg-slate-50'}"
          >
            <span class="min-w-0">
              <span class="block text-sm font-semibold text-slate-900 truncate">{c.name}</span>
              <span class="block text-xs text-slate-500 truncate">{c.detail}</span>
            </span>
            {#if c.id === selectedClass.treasurer_id}
              <span class="px-2 py-0.5 text-[10px] font-semibold bg-amber-100 text-amber-700 border border-amber-200 whitespace-nowrap shrink-0">obecny</span>
            {/if}
          </button>
        {:else}
          <p class="text-center text-xs text-slate-500 py-6">
            {treasurerCandidates.length === 0 ? 'Brak rodziców w klasie — przekaż kod dostępu i zatwierdź zgłoszenia.' : 'Brak wyników dla tego wyszukiwania.'}
          </p>
        {/each}
      </div>
      <div class="flex justify-end gap-2 pt-4 text-xs">
        <button type="button" onclick={() => (isTreasurerOpen = false)} class="px-4 py-2 text-slate-500 hover:bg-slate-100 whitespace-nowrap">Anuluj</button>
        <button
          type="button"
          onclick={handleSetTreasurer}
          disabled={busy || !treasurerChoice || treasurerChoice === selectedClass.treasurer_id}
          class="px-5 py-2 bg-amber-600 hover:bg-amber-700 text-white font-semibold disabled:opacity-40 whitespace-nowrap"
        >
          Nadaj rolę skarbnika
        </button>
      </div>
    </div>
  </div>
{/if}

<!-- Modal: Edit Class -->
{#if isEditOpen}
  <div class="fixed inset-0 z-50 flex items-center justify-center bg-slate-900/60 p-4">
    <div class="bg-white border border-slate-300 max-w-md w-full p-6 text-slate-900 relative border-t-4 border-t-indigo-600">
      <button onclick={() => (isEditOpen = false)} aria-label="Zamknij" class="absolute top-4 right-4 text-slate-500 hover:text-slate-900">
        <X class="w-5 h-5" />
      </button>
      <h3 class="text-lg font-bold mb-4">Edytuj dane klasy</h3>
      <form onsubmit={handleUpdateClass} class="space-y-4 text-xs">
        <div>
          <label for="class-edit-name" class="block font-medium text-slate-600 mb-1">Nazwa klasy</label>
          <input id="class-edit-name" type="text" required bind:value={formName} class={inputClass} />
        </div>
        <div>
          <label for="class-edit-school" class="block font-medium text-slate-600 mb-1">Szkoła</label>
          <input id="class-edit-school" type="text" bind:value={formSchool} class={inputClass} />
        </div>
        <div>
          <label for="class-edit-desc" class="block font-medium text-slate-600 mb-1">Opis</label>
          <textarea id="class-edit-desc" bind:value={formDesc} rows="2" class={inputClass}></textarea>
        </div>
        <div>
          <label for="class-edit-code" class="block font-medium text-slate-600 mb-1">Kod dostępu</label>
          <input id="class-edit-code" type="text" required bind:value={formCode} class="{inputClass} font-mono text-amber-600" />
        </div>
        <div class="flex justify-end gap-2 pt-2">
          <button type="button" onclick={() => (isEditOpen = false)} class="px-4 py-2 text-slate-500 hover:bg-slate-100 whitespace-nowrap">Anuluj</button>
          <button type="submit" disabled={busy} class="px-5 py-2 bg-purple-600 hover:bg-purple-500 text-white font-semibold disabled:opacity-50 whitespace-nowrap">
            Zapisz zmiany
          </button>
        </div>
      </form>
    </div>
  </div>
{/if}
