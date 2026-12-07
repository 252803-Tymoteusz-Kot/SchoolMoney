<script lang="ts">
  import { zl, num } from '../../lib/money';
  import { auth } from '../../lib/state/auth.svelte';
  import { router } from '../../lib/router.svelte';
  import { api } from '../../lib/api/schoolmoney';
  import type { Child, SchoolClass, Collection } from '../../lib/types';
  import { membership } from '../../lib/state/membership.svelte';
  import { sync, onSync } from '../../lib/state/sync.svelte';
  import { defaultAvatar } from '../../lib/avatars';
  import JoinClassPanel from './JoinClassPanel.svelte';
  import PayModal, { type DueRow } from './PayModal.svelte';

  let { onOpenTopup }: { onOpenTopup?: () => void } = $props();

  interface PaymentRow {
    collection: Collection;
    childId: string;
    childName: string;
    paid: number;
    remaining: number;
    payable: boolean; // open and something left to pay
  }

  let children = $state<Child[]>([]);
  let classes = $state<SchoolClass[]>([]);
  let payments = $state<PaymentRow[]>([]);
  let loading = $state<boolean>(true);
  let showJoin = $state<boolean>(false);
  let payRows = $state<DueRow[] | null>(null);
  let notice = $state<string | null>(null);

  const dueRows = $derived(payments.filter((p) => p.payable));
  const dueTotal = $derived(dueRows.reduce((s, p) => s + p.remaining, 0));
  // Classes this user runs: as treasurer or as the owner (creator) of the class.
  const managed = $derived(classes.filter((c) => c.is_treasurer || c.is_owner));

  $effect(() => {
    load();
  });
  // Live updates: approvals, new collections, payments made by the other parent...
  onSync(() => load(true));

  async function load(silent = false) {
    if (!silent) loading = true;
    try {
      const [chList, clList, colList] = await Promise.all([
        api.children.list().catch(() => [] as Child[]),
        api.classes.list().catch(() => [] as SchoolClass[]),
        api.collections.list().catch(() => [] as Collection[]),
      ]);
      children = chList;
      classes = clList;
      membership.classes = clList;
      membership.loaded = true;

      // per-child payment state comes from each collection's detail
      const details = await Promise.all(colList.map((c) => api.collections.get(c.id).catch(() => null)));
      const rows: PaymentRow[] = [];
      for (const col of details) {
        if (!col) continue;
        for (const cs of col.children_status ?? []) {
          if (cs.parent_id !== auth.user?.id) continue;
          const remaining = Math.max(0, +(col.amount_per_child - cs.total_paid).toFixed(2));
          rows.push({
            collection: col,
            childId: cs.child_id,
            childName: `${cs.first_name} ${cs.last_name}`,
            paid: cs.total_paid,
            remaining,
            payable: !col.is_closed && remaining > 0,
          });
        }
      }
      // due first (nearest deadline first), then paid, closed last
      const rank = (r: PaymentRow) => (r.payable ? 0 : r.collection.is_closed ? 2 : 1);
      rows.sort((a, b) => rank(a) - rank(b) || a.collection.end_date.localeCompare(b.collection.end_date));
      payments = rows;
    } finally {
      loading = false;
    }
  }

  function classInfo(classId: string) {
    return classes.find((c) => c.id === classId);
  }

  function dueFor(childId: string) {
    return dueRows.filter((r) => r.childId === childId);
  }

  function toDue(rows: PaymentRow[]): DueRow[] {
    return rows.map((r) => ({
      collectionId: r.collection.id,
      collectionTitle: r.collection.title,
      childId: r.childId,
      childName: r.childName,
      remaining: r.remaining,
      endDate: formatDate(r.collection.end_date),
    }));
  }

  function formatDate(iso: string) {
    const [y, m, d] = iso.split('-');
    return d && m && y ? `${d}.${m}.${y}` : iso;
  }

  async function afterPay() {
    payRows = null;
    notice = 'Wpłata zapisana. Potwierdzenie znajdziesz w historii zbiórki i w portfelu.';
    setTimeout(() => (notice = null), 5000);
    await load(true);
    sync.notify();
  }
</script>

<div class="space-y-10">
  <!-- Heading: what is the state, what to do -->
  <div class="flex flex-col md:flex-row md:items-end justify-between gap-4">
    <div>
      <h1 class="text-4xl">Moje dzieci</h1>
      {#if loading}
        <p class="text-slate-500 mt-2">Ładowanie…</p>
      {:else if children.length === 0}
        <p class="text-slate-600 mt-2">
          Dodaj dziecko i zapisz je do klasy kodem od skarbnika albo
          <button onclick={() => router.navigate('/classes')} class="underline font-semibold hover:text-slate-900">załóż własną klasę</button>.
        </p>
      {:else if dueTotal > 0}
        <p class="text-slate-600 mt-2">
          Do zapłaty masz <strong class="text-rose-600 tabular-nums">{zl(dueTotal)}</strong>. Kliknij „Zapłać” przy dziecku albo w tabeli.
        </p>
      {:else}
        <p class="text-slate-600 mt-2">Wszystkie składki są opłacone.</p>
      {/if}
    </div>
    {#if !loading && dueTotal > auth.balance && onOpenTopup}
      <div class="flex items-center gap-3 border border-amber-300 bg-amber-50 px-4 py-3 text-sm">
        <span>Na koncie masz {zl(auth.balance)}, brakuje {zl((dueTotal - auth.balance))}.</span>
        <button onclick={onOpenTopup} class="bg-slate-900 text-white font-semibold px-3 py-1.5 shrink-0 whitespace-nowrap">Doładuj</button>
      </div>
    {/if}
  </div>

  {#if notice}
    <p class="p-3 border border-emerald-300 bg-emerald-50 text-emerald-800" role="status">{notice}</p>
  {/if}

  <!-- Treasurer: the class(es) this user runs -->
  {#each managed as cl (cl.id)}
    <div class="flex flex-col sm:flex-row sm:items-center justify-between gap-3 bg-white border border-slate-300 border-l-4 border-l-slate-900 px-5 py-4">
      <div class="min-w-0">
        <p class="font-semibold">
          {cl.is_treasurer ? 'Prowadzisz klasę' : 'Twoja klasa'} {cl.name}
          {#if cl.is_treasurer}<span class="ml-1 px-2 py-0.5 text-[11px] font-semibold bg-amber-100 text-amber-700 border border-amber-200 whitespace-nowrap align-middle">skarbnik</span>{/if}
        </p>
        <p class="text-sm text-slate-600">
          {#if !cl.treasurer_id}
            <strong class="text-rose-600">Klasa nie ma jeszcze skarbnika.</strong>
          {:else if !cl.is_treasurer}
            Skarbnik: {cl.treasurer_name}.
          {/if}
          {cl.approved_children_count ?? 0} dzieci w klasie.
          {#if (cl.pending_children_count ?? 0) > 0}
            <strong class="text-amber-700">Zgłoszenia do zatwierdzenia: {cl.pending_children_count}.</strong>
          {:else}
            Brak zgłoszeń do zatwierdzenia.
          {/if}
        </p>
      </div>
      <div class="flex gap-2 shrink-0">
        <button onclick={() => router.navigate('/classes')} class="px-4 py-2 border border-slate-900 font-semibold hover:bg-slate-900 hover:text-white transition-colors whitespace-nowrap">
          {(cl.pending_children_count ?? 0) > 0 ? 'Zatwierdź dzieci' : !cl.treasurer_id ? 'Wyznacz skarbnika' : 'Otwórz klasę'}
        </button>
        {#if cl.is_treasurer}
          <button onclick={() => router.navigate('/collections')} class="px-4 py-2 bg-slate-900 text-white font-semibold hover:bg-slate-700 transition-colors whitespace-nowrap">
            Zbiórki klasy
          </button>
        {/if}
      </div>
    </div>
  {/each}

  <!-- Student ID cards -->
  <section aria-label="Legitymacje dzieci" class="grid sm:grid-cols-2 lg:grid-cols-3 gap-5">
    {#each children as ch (ch.id)}
      {@const due = dueFor(ch.id)}
      {@const owed = due.reduce((s, r) => s + r.remaining, 0)}
      <article class="id-card flex flex-col">
        <div class="px-5 pt-4 pb-1 flex items-center justify-between text-xs text-slate-500">
          <span>Legitymacja szkolna</span>
          <button onclick={() => router.navigate('/children')} class="underline hover:text-slate-900">Edytuj dane</button>
        </div>
        <div class="px-5 pb-4 flex gap-4">
          <img src={ch.avatar_url || defaultAvatar('child', ch.first_name + ch.last_name)} alt=""
            class="w-20 h-24 object-cover bg-white border border-[var(--color-card-line)] shrink-0" />
          <div class="min-w-0">
            <h2 class="text-xl leading-tight">{ch.first_name} {ch.last_name}</h2>
            {#if (ch.classes ?? []).length === 0}
              <p class="text-sm text-slate-600 mt-1">Nie jest zapisane do klasy.</p>
            {/if}
            {#each ch.classes ?? [] as m (m.class_id)}
              {@const info = classInfo(m.class_id)}
              <dl class="text-sm mt-1.5 grid grid-cols-[auto_minmax(0,1fr)] gap-x-3">
                <dt class="text-slate-500">Klasa</dt>
                <dd class="font-semibold">
                  {m.class_name}
                  {#if m.status === 'pending'}<span class="font-normal text-amber-700"> (czeka na zatwierdzenie)</span>{/if}
                  {#if m.status === 'rejected'}<span class="font-normal text-rose-600"> (odrzucono)</span>{/if}
                </dd>
                {#if info?.school_name}<dt class="text-slate-500">Szkoła</dt><dd class="truncate" title={info.school_name}>{info.school_name}</dd>{/if}
                {#if info?.treasurer_name}<dt class="text-slate-500">Skarbnik</dt><dd class="truncate" title={info.treasurer_name}>{info.treasurer_name}</dd>{/if}
              </dl>
            {/each}
          </div>
        </div>
        <div class="mt-auto mx-5 py-3 border-t border-dashed border-[var(--color-card-line)] flex items-center justify-between gap-3">
          {#if owed > 0}
            <p>Do zapłaty <strong class="text-rose-600 tabular-nums">{zl(owed)}</strong></p>
            <button onclick={() => (payRows = toDue(due))} class="bg-slate-900 hover:bg-slate-700 text-white font-semibold px-4 py-2 transition-colors">Zapłać</button>
          {:else if (ch.classes ?? []).some((m) => m.status === 'approved')}
            <p class="text-emerald-700 font-semibold">Wszystko opłacone</p>
          {:else}
            <p class="text-slate-500 text-sm">Należności zostaną naliczone po dołączeniu do klasy.</p>
          {/if}
        </div>
      </article>
    {/each}

    <button
      onclick={() => (showJoin = !showJoin)}
      aria-expanded={showJoin}
      class="border-2 border-dashed border-[var(--color-card-line)] hover:border-slate-500 min-h-24 md:min-h-52 flex flex-col items-center justify-center gap-2 p-6 text-center transition-colors"
    >
      <span class="text-lg font-semibold">{children.length === 0 ? 'Dodaj pierwsze dziecko' : 'Dodaj dziecko lub zapisz do klasy'}</span>
      <span class="text-sm text-slate-500">Wymagany jest kod dostępu do klasy.</span>
    </button>
  </section>

  {#if showJoin || (!loading && children.length === 0)}
    <JoinClassPanel {children} onChanged={load} />
  {/if}

  <!-- One list of everything there is to pay -->
  {#if payments.length > 0}
    <section>
      <h2 class="text-2xl mb-3">Płatności za dzieci</h2>
      <div class="bg-white border border-slate-300 overflow-x-auto">
        <table class="w-full text-left">
          <thead class="text-sm text-slate-500 border-b border-slate-300 bg-slate-50">
            <tr>
              <th class="font-medium px-4 py-2.5">Zbiórka</th>
              <th class="font-medium px-4 py-2.5">Dziecko</th>
              <th class="font-medium px-4 py-2.5">Termin</th>
              <th class="font-medium px-4 py-2.5 text-right">Wpłacono</th>
              <th class="font-medium px-4 py-2.5 text-right">Stan</th>
              <th class="px-4 py-2.5"><span class="sr-only">Akcja</span></th>
            </tr>
          </thead>
          <tbody>
            {#each payments as p (p.collection.id + p.childId)}
              <tr class="border-b border-slate-200 last:border-0">
                <td class="px-4 py-3">
                  <button onclick={() => router.navigate(`/collections?id=${p.collection.id}`)} class="text-left hover:underline">{p.collection.title}</button>
                  <span class="block text-sm text-slate-500">{p.collection.class_name}</span>
                </td>
                <td class="px-4 py-3">{p.childName.split(' ')[0]}</td>
                <td class="px-4 py-3 tabular-nums whitespace-nowrap">{formatDate(p.collection.end_date)}</td>
                <td class="px-4 py-3 text-right tabular-nums whitespace-nowrap">{num(p.paid)} z {zl(p.collection.amount_per_child)}</td>
                <td class="px-4 py-3 text-right whitespace-nowrap">
                  {#if p.collection.is_closed}
                    <span class="text-slate-500">zbiórka zamknięta</span>
                  {:else if p.remaining > 0}
                    <span class="text-rose-600 font-semibold">brakuje {zl(p.remaining)}</span>
                  {:else}
                    <span class="text-emerald-700 font-semibold">opłacone</span>
                  {/if}
                </td>
                <td class="px-4 py-3 text-right">
                  {#if p.payable}
                    <button onclick={() => (payRows = toDue([p]))} class="border border-slate-900 hover:bg-slate-900 hover:text-white font-semibold px-3 py-1.5 text-sm transition-colors">Zapłać</button>
                  {/if}
                </td>
              </tr>
            {/each}
          </tbody>
        </table>
      </div>
    </section>
  {/if}
</div>

{#if payRows}
  <PayModal rows={payRows} onClose={() => (payRows = null)} onPaid={afterPay} onTopup={onOpenTopup} />
{/if}
