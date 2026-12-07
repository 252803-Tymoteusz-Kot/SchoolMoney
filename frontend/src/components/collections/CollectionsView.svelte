<script lang="ts">
  import { zl, num } from '../../lib/money';
  import { untrack } from 'svelte';
  import { auth } from '../../lib/state/auth.svelte';
  import { confirmDialog } from '../../lib/state/dialog.svelte';
  import { sync, onSync } from '../../lib/state/sync.svelte';
  import { router } from '../../lib/router.svelte';
  import { api } from '../../lib/api/schoolmoney';
  import { collectionLogo } from '../../lib/logo';
  import { invoiceNumber } from '../../lib/invoice';
  import InvoicePreview from './InvoicePreview.svelte';
  import type {
    Collection,
    SchoolClass,
    CollectionInvoice,
    CollectionAudit
  } from '../../lib/types';
  import {
    CircleDollarSign,
    Plus,
    Calendar,
    Lock,
    Receipt,
    FileText,
    History,
    Users,
    AlertCircle,
    CheckCircle,
    X,
    ArrowDownLeft,
    ArrowUpRight
  } from 'lucide-svelte';

  let collections = $state<Collection[]>([]);
  let selectedCol = $state<Collection | null>(null);
  let classes = $state<SchoolClass[]>([]);
  let invoices = $state<CollectionInvoice[]>([]);
  let auditLog = $state<CollectionAudit | null>(null);

  let filterStatus = $state<'all' | 'active' | 'closed'>('all');
  let loading = $state<boolean>(true);
  let error = $state<string | null>(null);
  let successMsg = $state<string | null>(null);

  // Modals
  let isCreateOpen = $state<boolean>(false);
  let isPayOpen = $state<boolean>(false);
  let isPayoutOpen = $state<boolean>(false);
  let isDepositOpen = $state<boolean>(false);

  // Create form
  let newClassId = $state<string>('');
  let newTitle = $state<string>('');
  let newDesc = $state<string>('');
  let newAmount = $state<number>(100);
  let newStartDate = $state<string>('2026-11-01');
  let newEndDate = $state<string>('2026-12-15');

  // Pay form
  let payChildId = $state<string>('');
  let payAmount = $state<number>(100);

  // Payout form
  let payoutAmount = $state<number>(50);
  let payoutDesc = $state<string>('');

  // Deposit form
  let depositAmount = $state<number>(50);
  let depositDesc = $state<string>('');

  // Invoice form
  let previewInvoice = $state<CollectionInvoice | null>(null);

  $effect(() => {
    loadCollections();
    loadClassesAndChildren();
  });
  // Live updates: payments of other parents, new collections, treasurer changes...
  onSync(() => {
    loadCollections(true);
    loadClassesAndChildren();
  });

  async function loadClassesAndChildren() {
    try {
      const cls = await api.classes.list();
      classes = cls.filter((c) => c.is_treasurer);
      if (classes.length > 0 && !newClassId) newClassId = classes[0].id;
    } catch {}
  }

  async function loadCollections(silent = false) {
    if (!silent) {
      loading = true;
      error = null;
    }
    try {
      const statusParam = filterStatus === 'all' ? undefined : filterStatus;
      collections = await api.collections.list({ status: statusParam });
      if (selectedCol) {
        const id = selectedCol.id;
        const [refreshed, invs, audit] = await Promise.all([
          api.collections.get(id),
          api.collections.getInvoices(id).catch(() => invoices),
          api.collections.getAudit(id).catch(() => auditLog),
        ]);
        if (selectedCol?.id === id) {
          selectedCol = refreshed;
          invoices = invs;
          auditLog = audit;
        }
      }
    } catch (e: unknown) {
      if (!silent) error = (e as Error).message || 'Błąd pobierania zbiórek';
    } finally {
      loading = false;
    }
  }

  async function openCollectionDetail(col: Collection) {
    try {
      const detail = await api.collections.get(col.id);
      selectedCol = detail;
      router.setParam('id', detail.id); // deep link: /collections?id=...
      const [invs, audit] = await Promise.all([
        api.collections.getInvoices(col.id).catch(() => []),
        api.collections.getAudit(col.id).catch(() => ({ payments: [], payouts: [] })),
      ]);
      invoices = invs;
      auditLog = audit;
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd otwierania szczegółów zbiórki';
      router.setParam('id', null);
    }
  }

  function closeCollectionDetail() {
    selectedCol = null;
    router.setParam('id', null);
  }

  // Open the collection given in the URL (e.g. a link from the dashboard) and follow back/forward.
  $effect(() => {
    const id = router.param('id');
    untrack(() => {
      if (id && selectedCol?.id !== id) openCollectionDetail({ id } as Collection);
      else if (!id && selectedCol) selectedCol = null;
    });
  });

  // Only the child's own parent can pay its fee.
  const myPayableChildren = $derived(
    (selectedCol?.children_status ?? []).filter((c) => c.parent_id === auth.user?.id && !c.is_fully_paid)
  );

  function openPayModal(targetChildId?: string, defaultAmt?: number) {
    if (targetChildId) {
      payChildId = targetChildId;
    } else if (myPayableChildren.length > 0) {
      const first = myPayableChildren[0];
      payChildId = first.child_id;
      defaultAmt = Math.max(0, (selectedCol?.amount_per_child ?? 0) - first.total_paid);
    }
    payAmount = defaultAmt || selectedCol?.amount_per_child || 100;
    isPayOpen = true;
  }

  async function handlePay(e: Event) {
    e.preventDefault();
    if (!selectedCol || !payChildId || payAmount <= 0) return;
    try {
      const res = await api.collections.pay(selectedCol.id, payChildId, payAmount);
      auth.updateBalance(res.payer_new_balance);
      isPayOpen = false;
      successMsg = `Wpłacono ${zl(payAmount)}.`;
      await openCollectionDetail(selectedCol);
      await loadCollections();
      sync.notify();
      setTimeout(() => (successMsg = null), 2500);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd wpłaty na zbiórkę';
    }
  }

  async function handleRefund(paymentId: string) {
    if (!selectedCol) return;
    const ok = await confirmDialog({
      title: 'Wycofać tę wpłatę?',
      message: 'Pieniądze wrócą na Twoje konto w SchoolMoney. Jeśli skarbnik wypłacił już część środków, zwrot będzie częściowy.',
      confirmLabel: 'Wycofaj wpłatę',
      danger: true,
    });
    if (!ok) return;
    try {
      const res = await api.collections.refund(selectedCol.id, paymentId);
      auth.updateBalance(res.new_user_balance);
      successMsg = res.partial
        ? `Skarbnik wypłacił już część pieniędzy, więc zwrócono ${zl(res.refunded_amount)}. Pozostałe ${zl(res.remaining_paid)} zostaje jako wpłata.`
        : `Wycofano wpłatę — ${zl(res.refunded_amount)} wróciło na Twoje konto.`;
      await openCollectionDetail(selectedCol);
      await loadCollections();
      sync.notify();
      setTimeout(() => (successMsg = null), 2500);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd wycofania wpłaty';
    }
  }

  async function handlePayout(e: Event) {
    e.preventDefault();
    if (!selectedCol || payoutAmount <= 0) return;
    try {
      const res = await api.collections.payout(selectedCol.id, payoutAmount, payoutDesc);
      auth.updateBalance(res.treasurer_balance);
      isPayoutOpen = false;
      successMsg = `Wypłacono ${zl(payoutAmount)} na Twoje konto. Rachunek dodano do zbiórki.`;
      await openCollectionDetail(selectedCol);
      await loadCollections();
      sync.notify();
      setTimeout(() => (successMsg = null), 2500);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd wypłaty ze zbiórki';
    }
  }

  async function handleDepositBack(e: Event) {
    e.preventDefault();
    if (!selectedCol || depositAmount <= 0) return;
    try {
      const res = await api.collections.deposit(selectedCol.id, depositAmount, depositDesc);
      auth.updateBalance(res.treasurer_balance);
      isDepositOpen = false;
      successMsg = `Przelano ${zl(depositAmount)} z powrotem na zbiórkę.`;
      await openCollectionDetail(selectedCol);
      await loadCollections();
      sync.notify();
      setTimeout(() => (successMsg = null), 2500);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd zwrotu środków na zbiórkę';
    }
  }

  async function handleCloseCollection() {
    if (!selectedCol) return;
    const ok = await confirmDialog({
      title: 'Zamknąć zbiórkę?',
      message: 'Niewykorzystane środki z subkonta zostaną automatycznie i proporcjonalnie zwrócone rodzicom. Po zamknięciu nie będzie można wypłacać ani wpłacać pieniędzy.',
      confirmLabel: 'Zamknij zbiórkę',
      danger: true,
    });
    if (!ok) return;
    try {
      const res = await api.collections.close(selectedCol.id);
      successMsg = `Zbiórka zamknięta. Zwrócono ${zl(res.total_refunded_amount)} (rodzice: ${res.refunded_parents_count}).`;
      await openCollectionDetail(selectedCol);
      await loadCollections();
      sync.notify();
      setTimeout(() => (successMsg = null), 4000);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd zamykania zbiórki';
    }
  }

  function openCreateModal() {
    newTitle = '';
    newDesc = '';
    newAmount = 100;
    newStartDate = new Date().toISOString().split('T')[0];
    const endD = new Date();
    endD.setDate(endD.getDate() + 30);
    newEndDate = endD.toISOString().split('T')[0];
    isCreateOpen = true;
  }

  async function handleCreateCollection(e: Event) {
    e.preventDefault();
    if (!newClassId || !newTitle || newAmount <= 0) return;
    try {
      const created = await api.collections.create({
        class_id: newClassId,
        title: newTitle,
        description: newDesc,
        amount_per_child: newAmount,
        start_date: newStartDate,
        end_date: newEndDate,
      });
      isCreateOpen = false;
      successMsg = `Utworzono zbiórkę „${created.title}”.`;
      await loadCollections();
      await openCollectionDetail(created);
      setTimeout(() => (successMsg = null), 3000);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd tworzenia zbiórki';
    }
  }
</script>

<div class="space-y-6">
  <!-- Header -->
  <div class="flex flex-col sm:flex-row sm:items-center justify-between gap-4">
    <div>
      <h1 class="text-3xl font-bold text-slate-900">Zbiórki
      </h1>
      <p class="text-xs text-slate-500 mt-1">
        Ewidencja i rozliczenia zbiórek klasowych z dedykowanymi subkontami.
      </p>
    </div>

    <!-- Create Button (only a class treasurer can start a collection) -->
    {#if auth.isTreasurer}
      <button
        onclick={openCreateModal}
        class="px-4 py-2.5 bg-emerald-600 hover:bg-emerald-500 text-white font-semibold text-sm transition-colors flex items-center gap-2 self-start sm:self-auto"
      >
        <Plus class="w-4 h-4" />
        Utwórz nową zbiórkę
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

  <!-- Filters -->
  <div class="flex items-center gap-2">
    <button
      onclick={() => { filterStatus = 'all'; loadCollections(); }}
      class="px-3 py-1.5 text-xs font-semibold transition-colors {filterStatus === 'all' ? 'bg-slate-100 text-slate-900' : 'bg-slate-50 text-slate-500 hover:text-slate-900'}"
    >
      Wszystkie ({collections.length})
    </button>
    <button
      onclick={() => { filterStatus = 'active'; loadCollections(); }}
      class="px-3 py-1.5 text-xs font-semibold transition-colors {filterStatus === 'active' ? 'bg-emerald-600 text-white' : 'bg-slate-50 text-slate-500 hover:text-slate-900'}"
    >
      Aktywne
    </button>
    <button
      onclick={() => { filterStatus = 'closed'; loadCollections(); }}
      class="px-3 py-1.5 text-xs font-semibold transition-colors {filterStatus === 'closed' ? 'bg-purple-600 text-white' : 'bg-slate-50 text-slate-500 hover:text-slate-900'}"
    >
      Zamknięte
    </button>
  </div>

  <!-- Collections Cards Grid -->
  {#if loading}
    <div class="text-center py-12 text-slate-500 text-sm">Ładowanie…</div>
  {:else if collections.length === 0}
    <div class="p-12 text-center bg-white border border-slate-200">
      <CircleDollarSign class="w-12 h-12 text-slate-600 mx-auto mb-3" />
      <h3 class="text-lg font-bold text-slate-900 mb-1">Brak zbiórek</h3>
      <p class="text-xs text-slate-500 max-w-sm mx-auto mb-4">
        Brak zbiórek w tej kategorii.
      </p>
      {#if auth.isTreasurer}
        <button onclick={openCreateModal} class="px-4 py-2 bg-emerald-600 hover:bg-emerald-500 text-white font-semibold text-xs">
          Utwórz pierwszą zbiórkę
        </button>
      {/if}
    </div>
  {:else}
    <div class="grid grid-cols-1 md:grid-cols-2 lg:grid-cols-3 gap-5">
      {#each collections as col}
        <div
          role="button"
          tabindex="0"
          onclick={() => openCollectionDetail(col)}
          onkeydown={(e) => (e.key === 'Enter' || e.key === ' ') && (e.preventDefault(), openCollectionDetail(col))}
          class="bg-white border border-slate-200 p-5 hover:border-emerald-500/50 transition-colors cursor-pointer flex flex-col justify-between group {selectedCol?.id === col.id ? 'ring-2 ring-emerald-500' : ''}"
        >
          <div>
            <!-- Header with logo -->
            <div class="flex items-center gap-3.5 mb-3.5">
              <img
                src={collectionLogo(col)}
                alt="Logo"
                class="w-14 h-14 object-cover bg-slate-50 border border-slate-200 shrink-0"
              />
              <div class="overflow-hidden">
                <div class="flex items-center gap-2">
                  <h3 class="font-bold text-sm text-slate-900 group-hover:text-emerald-600 transition-colors truncate">
                    {col.title}
                  </h3>
                </div>
                <div class="text-xs text-purple-600 font-medium truncate mt-0.5">{col.class_name}</div>
                <div class="text-[11px] text-slate-500 mt-0.5">Skarbnik: {col.author_name}</div>
              </div>
            </div>

            <!-- Description -->
            <p class="text-xs text-slate-600 line-clamp-2 mb-4 leading-relaxed">
              {col.description || 'Brak dodatkowego opisu.'}
            </p>

            <!-- Status and Dates -->
            <div class="flex items-center justify-between text-xs mb-3 p-2 bg-slate-50 border border-slate-200">
              <div class="flex items-center gap-1.5 text-slate-500 text-[11px]">
                <Calendar class="w-3.5 h-3.5" />
                <span>Do: {col.end_date}</span>
              </div>
              {#if col.is_closed}
                <span class="px-2 py-0.5 text-[10px] font-semibold bg-purple-100 text-purple-700 border border-purple-200">
                  Zamknięta
                </span>
              {:else}
                <span class="px-2 py-0.5 text-[10px] font-semibold bg-emerald-100 text-emerald-700 border border-emerald-200">
                  Aktywna
                </span>
              {/if}
            </div>
          </div>

          <!-- Bottom Financials -->
          <div class="pt-3 border-t border-slate-200 flex items-center justify-between text-xs">
            <div>
              <span class="text-[10px] text-slate-500 block">Stawka na dziecko:</span>
              <span class="font-bold text-emerald-600 text-sm">{zl(col.amount_per_child)}</span>
            </div>
            <div class="text-right">
              <span class="text-[10px] text-slate-500 block">Na subkoncie:</span>
              <span class="font-bold text-slate-900 text-sm">{zl(col.balance)}</span>
            </div>
          </div>
        </div>
      {/each}
    </div>
  {/if}

  <!-- Selected Collection Detail Modal / Drawer -->
  {#if selectedCol}
    <div class="fixed inset-0 z-50 flex items-center justify-center bg-slate-900/60 p-4 overflow-y-auto">
      <div class="bg-white border border-slate-300 max-w-4xl w-full p-6 text-slate-900 relative my-8 max-h-[90vh] overflow-y-auto space-y-6 border-t-4 border-t-indigo-600">
        <button
          onclick={closeCollectionDetail}
          class="absolute top-4 right-4 text-slate-500 hover:text-slate-900 p-1 hover:bg-slate-100"
        >
          <X class="w-6 h-6" />
        </button>

        <!-- Top Banner -->
        <div class="flex flex-col sm:flex-row sm:items-center justify-between gap-4 pt-2">
          <div class="flex items-center gap-4">
            <img
              src={collectionLogo(selectedCol)}
              alt="Logo"
              class="w-16 h-16 object-cover bg-slate-50 border border-slate-200 shrink-0"
            />
            <div>
              <div class="flex items-center gap-2">
                <h2 class="text-xl font-bold text-slate-900">{selectedCol.title}</h2>
                {#if selectedCol.is_closed}
                  <span class="px-2 py-0.5 text-[10px] font-bold bg-purple-100 text-purple-700 border border-purple-200">
                    ZAMKNIĘTA
                  </span>
                {/if}
              </div>
              <div class="text-xs text-purple-600 font-semibold">{selectedCol.class_name} • Skarbnik: {selectedCol.author_name}</div>
              <div class="text-[11px] text-slate-500 mt-1">Okres trwania: {selectedCol.start_date} do {selectedCol.end_date}</div>
            </div>
          </div>
        </div>

        <!-- Description -->
        {#if selectedCol.description}
          <p class="text-xs text-slate-600 leading-relaxed bg-slate-50 p-4 border border-slate-200">
            {selectedCol.description}
          </p>
        {/if}

        <!-- Financial summary -->
        <div class="grid grid-cols-1 sm:grid-cols-3 gap-3">
          <div class="p-4 bg-slate-50 border border-slate-200">
            <span class="text-[11px] text-slate-500 block">Kwota na dziecko:</span>
            <div class="text-xl font-bold text-emerald-600 mt-1">{zl(selectedCol.amount_per_child)}</div>
          </div>
          <div class="p-4 bg-slate-50 border border-slate-200">
            <span class="text-[11px] text-slate-500 block">Na subkoncie:</span>
            <div class="text-xl font-bold text-slate-900 mt-1">{zl(selectedCol.balance)}</div>
          </div>
          <div class="p-4 bg-slate-50 border border-slate-200">
            <span class="text-[11px] text-slate-500 block">Numer subkonta:</span>
            <div class="font-mono text-xs font-bold text-slate-800 truncate mt-1">{selectedCol.iban}</div>
          </div>
        </div>

        <!-- Skarbnik Actions Toolbar (if current user is author) -->
        {#if selectedCol.author_id === auth.user?.id}
          <div class="p-4 bg-purple-50 border border-purple-200 space-y-3">
            <div class="flex items-center justify-between">
              <span class="text-xs font-bold text-purple-700 flex items-center gap-1.5">
                <Receipt class="w-4 h-4" />
                Panel skarbnika
              </span>
            </div>
            {#if selectedCol.is_closed}
              <p class="text-xs text-purple-700">Zbiórka jest zamknięta. Pozostałe środki wróciły do rodziców — wypłaty i wpłaty nie są już możliwe.</p>
            {:else}
            <div class="flex flex-wrap gap-2 text-xs">
              <button
                onclick={() => (isPayoutOpen = true)}
                disabled={selectedCol.balance <= 0}
                class="px-3 py-1.5 bg-slate-50 hover:bg-slate-100 border border-purple-200 text-purple-700 font-medium flex items-center gap-1.5 disabled:opacity-50"
              >
                <ArrowUpRight class="w-3.5 h-3.5 text-purple-600" />
                Wypłać pieniądze
              </button>

              <button
                onclick={() => (isDepositOpen = true)}
                class="px-3 py-1.5 bg-slate-50 hover:bg-slate-100 border border-purple-200 text-purple-700 font-medium flex items-center gap-1.5"
              >
                <ArrowDownLeft class="w-3.5 h-3.5 text-purple-600" />
                Oddaj niewykorzystane pieniądze
              </button>

              <button
                onclick={handleCloseCollection}
                class="px-3 py-1.5 bg-rose-600/80 hover:bg-rose-600 text-white font-medium flex items-center gap-1.5 ml-auto"
              >
                <Lock class="w-3.5 h-3.5" />
                Zamknij zbiórkę
              </button>
            </div>
            {/if}
          </div>
        {/if}

        <!-- Per-Child Payment Status Matrix -->
        <div class="space-y-3">
          <div class="flex items-center justify-between">
            <h3 class="text-sm font-bold text-slate-900 flex items-center gap-2">
              <Users class="w-4 h-4 text-emerald-600" />
              Wpłaty za dzieci
            </h3>
            <span class="text-xs text-slate-500">Wpłaty jednorazowe lub ratalne przypisane do profilu ucznia</span>
          </div>

          <div class="overflow-x-auto border border-slate-200 bg-slate-50">
            <table class="w-full text-left text-xs">
              <thead>
                <tr class="border-b border-slate-200 text-slate-500 text-[10px]">
                  <th class="py-2.5 px-3">Dziecko</th>
                  <th class="py-2.5 px-3">Rodzic</th>
                  <th class="py-2.5 px-3 text-right">Wpłacono</th>
                  <th class="py-2.5 px-3 text-right">Wymagane</th>
                  <th class="py-2.5 px-3 text-center">Status</th>
                  <th class="py-2.5 px-3 text-right">Akcja</th>
                </tr>
              </thead>
              <tbody class="divide-y divide-slate-100">
                {#if selectedCol.children_status}
                  {#each selectedCol.children_status as cs}
                    <tr class="hover:bg-slate-100">
                      <td class="py-2.5 px-3 font-semibold text-slate-900 flex items-center gap-2">
                        <img
                          src={cs.avatar_url || `https://api.dicebear.com/7.x/thumbs/svg?seed=${cs.first_name}`}
                          alt="Avatar"
                          class="w-7 h-7 bg-slate-100"
                        />
                        <span>{cs.first_name} {cs.last_name}</span>
                      </td>
                      <td class="py-2.5 px-3 text-slate-600">{cs.parent_name}</td>
                      <td class="py-2.5 px-3 text-right tabular-nums font-bold {cs.is_fully_paid ? 'text-emerald-600' : 'text-amber-600'}">
                        {zl(cs.total_paid)}
                      </td>
                      <td class="py-2.5 px-3 text-right tabular-nums text-slate-500">
                        {zl(selectedCol.amount_per_child)}
                      </td>
                      <td class="py-2.5 px-3 text-center">
                        {#if cs.is_fully_paid}
                          <span class="px-2 py-0.5 text-[10px] font-bold bg-emerald-50 text-emerald-600 border border-emerald-200">
                            Opłacone
                          </span>
                        {:else if cs.total_paid > 0}
                          <span class="px-2 py-0.5 text-[10px] font-bold bg-amber-50 text-amber-600 border border-amber-200">
                            Częściowo
                          </span>
                        {:else}
                          <span class="px-2 py-0.5 text-[10px] font-bold bg-slate-100 text-slate-500">
                            Nieopłacone
                          </span>
                        {/if}
                      </td>
                      <td class="py-2.5 px-3 text-right">
                        {#if !selectedCol.is_closed && cs.parent_id === auth.user?.id && !cs.is_fully_paid}
                          <button
                            onclick={() => openPayModal(cs.child_id, Math.max(0, selectedCol!.amount_per_child - cs.total_paid))}
                            class="px-2.5 py-1 bg-emerald-600/80 hover:bg-emerald-600 text-white text-[11px] font-semibold"
                          >
                            Opłać
                          </button>
                        {/if}
                      </td>
                    </tr>
                  {/each}
                {/if}
              </tbody>
            </table>
          </div>
        </div>

        <!-- Invoices & Receipts Section -->
        <div class="space-y-3">
          <h3 class="text-sm font-bold text-slate-900 flex items-center gap-2">
            <FileText class="w-4 h-4 text-purple-600" />
            Faktury i rachunki
          </h3>
          {#if invoices.length === 0}
            <div class="p-3 text-center text-xs text-slate-500 bg-slate-50 border border-slate-200">
              Brak — rachunek pojawi się przy pierwszej wypłacie.
            </div>
          {:else}
            <div class="grid grid-cols-1 sm:grid-cols-2 gap-2 text-xs">
              {#each invoices as inv}
                <div class="p-3 bg-slate-50 border border-slate-200 flex items-center justify-between">
                  <div>
                    <div class="font-bold text-slate-900">{inv.title}</div>
                    <div class="text-[10px] text-slate-500">Dodał: {inv.uploader_name} • {new Date(inv.created_at).toLocaleDateString('pl-PL')}</div>
                    <button
                      type="button"
                      onclick={() => (previewInvoice = inv)}
                      class="mt-1 inline-flex items-center gap-1 text-[11px] font-semibold text-purple-700 hover:text-purple-900"
                    >
                      <FileText class="w-3 h-3" />
                      Otwórz PDF ({invoiceNumber(inv)})
                    </button>
                  </div>
                  <div class="text-right tabular-nums font-bold text-purple-600 text-sm">
                    {zl(inv.amount)}
                  </div>
                </div>
              {/each}
            </div>
          {/if}
        </div>

        <!-- Public Transparent Audit Log -->
        <div class="space-y-3">
          <h3 class="text-sm font-bold text-slate-900 flex items-center gap-2">
            <History class="w-4 h-4 text-sky-600" />
            Historia zbiórki
          </h3>
          <p class="text-xs text-slate-500">
            Kto i kiedy zapłacił, oraz co skarbnik wypłacił.
          </p>

          <div class="grid grid-cols-1 md:grid-cols-2 gap-4 text-xs">
            <!-- Payments Log -->
            <div class="p-4 bg-slate-50 border border-slate-200 space-y-2">
              <span class="font-bold text-slate-600 block mb-2">Rejestr Wpłat:</span>
              {#if !auditLog?.payments || auditLog.payments.length === 0}
                <div class="text-slate-500 italic">Brak wpłat.</div>
              {:else}
                <div class="space-y-2 max-h-48 overflow-y-auto">
                  {#each auditLog.payments as p}
                    <div class="p-2 bg-white border border-slate-200 flex items-center justify-between text-[11px]">
                      <div>
                        <div><strong class="text-slate-900">{p.payer_name}</strong> za <span class="text-emerald-600">{p.child_name}</span></div>
                        <div class="text-slate-500 text-[10px]">{new Date(p.paid_at).toLocaleString('pl-PL')}</div>
                      </div>
                      <div class="text-right">
                        <span class="tabular-nums font-bold {p.status === 'refunded' ? 'line-through text-slate-500' : 'text-emerald-600'}">
                          +{zl(p.amount)}
                        </span>
                        {#if p.status === 'completed' && !selectedCol.is_closed && p.child_parent_id === auth.user?.id}
                          <button
                            onclick={() => handleRefund(p.payment_id)}
                            class="block text-[10px] text-rose-600 hover:underline mt-0.5"
                          >
                            Wycofaj wpłatę
                          </button>
                        {/if}
                      </div>
                    </div>
                  {/each}
                </div>
              {/if}
            </div>

            <!-- Payouts Log -->
            <div class="p-4 bg-slate-50 border border-slate-200 space-y-2">
              <span class="font-bold text-slate-600 block mb-2">Wypłaty skarbnika:</span>
              {#if !auditLog?.payouts || auditLog.payouts.length === 0}
                <div class="text-slate-500 italic">Brak wypłat.</div>
              {:else}
                <div class="space-y-2 max-h-48 overflow-y-auto">
                  {#each auditLog.payouts as po}
                    <div class="p-2 bg-white border border-slate-200 flex items-center justify-between text-[11px]">
                      <div>
                        <div class="text-purple-700 font-semibold">{po.description}</div>
                        <div class="text-slate-500 text-[10px]">{po.treasurer_name} • {new Date(po.created_at).toLocaleString('pl-PL')}</div>
                      </div>
                      <div class="tabular-nums font-bold text-rose-600">
                        -{zl(po.amount)}
                      </div>
                    </div>
                  {/each}
                </div>
              {/if}
            </div>
          </div>
        </div>
      </div>
    </div>
  {/if}
</div>

<!-- Modal: Pay for child -->
{#if isPayOpen}
  <div class="fixed inset-0 z-50 flex items-center justify-center bg-slate-900/60 p-4">
    <div class="bg-white border border-slate-300 max-w-md w-full p-6 text-slate-900 relative border-t-4 border-t-indigo-600">
      <button onclick={() => (isPayOpen = false)} class="absolute top-4 right-4 text-slate-500 hover:text-slate-900">
        <X class="w-5 h-5" />
      </button>
      <h3 class="text-lg font-bold mb-1">Opłać składkę</h3>
      <p class="text-xs text-slate-500 mb-4">Wpłata na zbiórkę dotyczy dziecka przypisanego do tej klasy.</p>

      <form onsubmit={handlePay} class="space-y-4 text-xs">
        <div>
          <label for="col-pay-child" class="block font-medium text-slate-600 mb-1">Twoje dziecko:</label>
          <select
            id="col-pay-child"
            bind:value={payChildId}
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-indigo-500"
          >
            {#each myPayableChildren as ch}
              <option value={ch.child_id}>
                {ch.first_name} {ch.last_name} — wpłacono {num(ch.total_paid)} z {zl(selectedCol?.amount_per_child)}
              </option>
            {/each}
          </select>
        </div>

        <div>
          <label for="col-pay-amount" class="block font-medium text-slate-600 mb-1">Kwota do zapłaty (zł):</label>
          <input
            id="col-pay-amount"
            type="number"
            min="1"
            step="0.01"
            required
            bind:value={payAmount}
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 tabular-nums text-sm font-bold text-slate-900 focus:outline-none focus:border-indigo-500"
          />
          <p class="text-[11px] text-slate-500 mt-1">
            Wspierane są wpłaty częściowe (np. w ratach). Środki zostaną pobrane z Twojego wirtualnego salda ({zl(auth.balance)}).
          </p>
        </div>

        <div class="flex justify-end gap-2 pt-2">
          <button type="button" onclick={() => (isPayOpen = false)} class="px-4 py-2 text-slate-500 hover:bg-slate-100">
            Anuluj
          </button>
          <button type="submit" class="px-5 py-2 bg-emerald-600 hover:bg-emerald-500 text-white font-semibold">
            Zapłać teraz
          </button>
        </div>
      </form>
    </div>
  </div>
{/if}

<!-- Modal: Treasurer Payout -->
{#if isPayoutOpen}
  <div class="fixed inset-0 z-50 flex items-center justify-center bg-slate-900/60 p-4">
    <div class="bg-white border border-slate-300 max-w-md w-full p-6 text-slate-900 relative border-t-4 border-t-indigo-600">
      <button onclick={() => (isPayoutOpen = false)} class="absolute top-4 right-4 text-slate-500 hover:text-slate-900">
        <X class="w-5 h-5" />
      </button>
      <h3 class="text-lg font-bold mb-1">Wypłata ze zbiórki</h3>
      <p class="text-xs text-slate-500 mb-4">Wypłata środków na realizację wydatków klasowych.</p>

      <form onsubmit={handlePayout} class="space-y-4 text-xs">
        <div>
          <label for="col-payout-amount" class="block font-medium text-slate-600 mb-1">Kwota wypłaty (maks. {selectedCol?.balance} PLN):</label>
          <input
            id="col-payout-amount"
            type="number"
            min="1"
            max={selectedCol?.balance}
            step="0.01"
            required
            bind:value={payoutAmount}
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 tabular-nums text-sm font-bold text-slate-900 focus:outline-none focus:border-purple-500"
          />
        </div>
        <div>
          <label for="col-payout-desc" class="block font-medium text-slate-600 mb-1">Cel wypłaty / opis:</label>
          <input
            id="col-payout-desc"
            type="text"
            required
            bind:value={payoutDesc}
            placeholder="np. Zaliczka za autokar, FV 2026/11/0457"
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-purple-500"
          />
          <p class="text-[11px] text-slate-500 mt-1">Z tego opisu i kwoty powstanie rachunek widoczny dla rodziców w sekcji faktur.</p>
        </div>
        <div class="flex justify-end gap-2 pt-2">
          <button type="button" onclick={() => (isPayoutOpen = false)} class="px-4 py-2 text-slate-500 hover:bg-slate-100">
            Anuluj
          </button>
          <button type="submit" class="px-5 py-2 bg-purple-600 hover:bg-purple-500 text-white font-semibold">
            Wypłać środki
          </button>
        </div>
      </form>
    </div>
  </div>
{/if}

<!-- Modal: Treasurer Deposit Back -->
{#if isDepositOpen}
  <div class="fixed inset-0 z-50 flex items-center justify-center bg-slate-900/60 p-4">
    <div class="bg-white border border-slate-300 max-w-md w-full p-6 text-slate-900 relative border-t-4 border-t-indigo-600">
      <button onclick={() => (isDepositOpen = false)} class="absolute top-4 right-4 text-slate-500 hover:text-slate-900">
        <X class="w-5 h-5" />
      </button>
      <h3 class="text-lg font-bold mb-1">Zwrot środków do zbiórki</h3>
      <p class="text-xs text-slate-500 mb-4">Zwrot niewykorzystanych środków na rachunek subkonta zbiórki.</p>

      <form onsubmit={handleDepositBack} class="space-y-4 text-xs">
        <div>
          <label for="col-dep-amount" class="block font-medium text-slate-600 mb-1">Kwota zwrotu (zł):</label>
          <input
            id="col-dep-amount"
            type="number"
            min="1"
            step="0.01"
            required
            bind:value={depositAmount}
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 tabular-nums text-sm font-bold text-slate-900 focus:outline-none focus:border-purple-500"
          />
        </div>
        <div>
          <label for="col-dep-desc" class="block font-medium text-slate-600 mb-1">Opis:</label>
          <input
            id="col-dep-desc"
            type="text"
            bind:value={depositDesc}
            placeholder="np. Zwrot reszty z biletów"
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-purple-500"
          />
        </div>
        <div class="flex justify-end gap-2 pt-2">
          <button type="button" onclick={() => (isDepositOpen = false)} class="px-4 py-2 text-slate-500 hover:bg-slate-100">
            Anuluj
          </button>
          <button type="submit" class="px-5 py-2 bg-purple-600 hover:bg-purple-500 text-white font-semibold">
            Zwróć do zbiórki
          </button>
        </div>
      </form>
    </div>
  </div>
{/if}

<!-- Modal: Create Collection -->
{#if isCreateOpen}
  <div class="fixed inset-0 z-50 flex items-center justify-center bg-slate-900/60 p-4">
    <div class="bg-white border border-slate-300 max-w-lg w-full p-6 text-slate-900 relative border-t-4 border-t-indigo-600">
      <button onclick={() => (isCreateOpen = false)} class="absolute top-4 right-4 text-slate-500 hover:text-slate-900">
        <X class="w-5 h-5" />
      </button>
      <h3 class="text-lg font-bold mb-1">Nowa zbiórka</h3>
      <p class="text-xs text-slate-500 mb-4">Dla nowej zbiórki zostanie automatycznie wygenerowany unikalny numer subkonta.</p>

      <form onsubmit={handleCreateCollection} class="space-y-4 text-xs">
        <div>
          <label for="col-create-class" class="block font-medium text-slate-600 mb-1">Klasa *</label>
          <select
            id="col-create-class"
            required
            bind:value={newClassId}
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-indigo-500"
          >
            {#each classes as cl}
              <option value={cl.id}>{cl.name} ({cl.school_name || 'Szkoła'})</option>
            {/each}
          </select>
        </div>

        <div>
          <label for="col-create-title" class="block font-medium text-slate-600 mb-1">Nazwa zbiórki *</label>
          <input
            id="col-create-title"
            type="text"
            required
            bind:value={newTitle}
            placeholder="np. Wycieczka klasowa do Torunia"
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-indigo-500"
          />
        </div>

        <div>
          <label for="col-create-desc" class="block font-medium text-slate-600 mb-1">Krótki opis</label>
          <textarea
            id="col-create-desc"
            bind:value={newDesc}
            rows="2"
            placeholder="Na co zbieramy, termin, co jest w cenie"
            class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-indigo-500"
          ></textarea>
        </div>

        <div class="grid grid-cols-2 gap-3">
          <div>
            <label for="col-create-amt" class="block font-medium text-slate-600 mb-1">Kwota na dziecko (zł) *</label>
            <input
              id="col-create-amt"
              type="number"
              min="1"
              step="0.01"
              required
              bind:value={newAmount}
              placeholder="150.00"
              class="w-full px-3 py-2 bg-slate-50 border border-slate-200 tabular-nums text-sm font-bold text-slate-900 focus:outline-none focus:border-indigo-500"
            />
          </div>
          <div>
            <span class="block font-medium text-slate-600 mb-1">Logo</span>
            <div class="flex items-center gap-2 p-1.5 bg-slate-50 border border-slate-200">
              <img src={collectionLogo({ title: newTitle || 'Zbiórka' })} alt="" class="w-8 h-8" />
              <span class="text-[11px] text-slate-500 leading-tight">Tworzone z nazwy</span>
            </div>
          </div>
        </div>

        <div class="grid grid-cols-2 gap-3">
          <div>
            <label for="col-create-start" class="block font-medium text-slate-600 mb-1">Data startu *</label>
            <input
              id="col-create-start"
              type="date"
              required
              bind:value={newStartDate}
              class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-indigo-500"
            />
          </div>
          <div>
            <label for="col-create-end" class="block font-medium text-slate-600 mb-1">Data końca *</label>
            <input
              id="col-create-end"
              type="date"
              required
              bind:value={newEndDate}
              class="w-full px-3 py-2 bg-slate-50 border border-slate-200 text-sm text-slate-900 focus:outline-none focus:border-indigo-500"
            />
          </div>
        </div>

        <div class="flex justify-end gap-2 pt-3">
          <button type="button" onclick={() => (isCreateOpen = false)} class="px-4 py-2 text-slate-500 hover:bg-slate-100">
            Anuluj
          </button>
          <button type="submit" class="px-5 py-2 bg-emerald-600 hover:bg-emerald-500 text-white font-semibold">
            Utwórz zbiórkę
          </button>
        </div>
      </form>
    </div>
  </div>
{/if}

{#if previewInvoice && selectedCol}
  <InvoicePreview invoice={previewInvoice} collection={selectedCol} onClose={() => (previewInvoice = null)} />
{/if}
