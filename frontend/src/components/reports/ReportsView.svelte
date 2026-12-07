<script lang="ts">
  import { zl } from '../../lib/money';
  import { api } from '../../lib/api/schoolmoney';
  import type {
    Collection,
    Child,
    SchoolClass,
    ReportCollection,
    ReportChild,
    ReportClass
  } from '../../lib/types';
  import {
    Printer,
    Download,
    CircleDollarSign,
    Users,
    GraduationCap,
    AlertCircle
  } from 'lucide-svelte';

  type ReportTab = 'collection' | 'child' | 'class';

  let activeTab = $state<ReportTab>('collection');

  // Selectors
  let collections = $state<Collection[]>([]);
  let children = $state<Child[]>([]);
  let classes = $state<SchoolClass[]>([]);

  let selectedColId = $state<string>('');
  let selectedChildId = $state<string>('');
  let selectedClassId = $state<string>('');

  // Report Data
  let colReport = $state<ReportCollection | null>(null);
  let childReport = $state<ReportChild | null>(null);
  let classReport = $state<ReportClass | null>(null);

  let loading = $state<boolean>(false);
  let error = $state<string | null>(null);

  $effect(() => {
    initReports();
  });

  // Child options: my own children plus (for a treasurer / class owner) every child of the classes
  // I can see. Promise.allSettled so one failing request does not empty all selectors.
  type ChildOption = { id: string; first_name: string; last_name: string; label: string };
  let childOptions = $state<ChildOption[]>([]);

  async function initReports() {
    const [cols, chs, cls] = await Promise.allSettled([
      api.collections.list(),
      api.children.list(),
      api.classes.list(),
    ]);
    collections = cols.status === 'fulfilled' ? cols.value : [];
    children = chs.status === 'fulfilled' ? chs.value : [];
    classes = cls.status === 'fulfilled' ? cls.value : [];

    const opts = new Map<string, ChildOption>();
    for (const ch of children) {
      opts.set(ch.id, { id: ch.id, first_name: ch.first_name, last_name: ch.last_name, label: 'Moje dziecko' });
    }
    const managed = classes.filter((c) => c.is_treasurer || c.is_owner);
    const perClass = await Promise.allSettled(managed.map((c) => api.classes.getChildren(c.id)));
    perClass.forEach((r, i) => {
      if (r.status !== 'fulfilled') return;
      for (const cc of r.value) {
        if (cc.status !== 'approved' || opts.has(cc.child_id)) continue;
        opts.set(cc.child_id, { id: cc.child_id, first_name: cc.first_name, last_name: cc.last_name, label: managed[i].name });
      }
    });
    childOptions = [...opts.values()].sort((a, b) => a.last_name.localeCompare(b.last_name, 'pl'));

    if (collections.length > 0) {
      selectedColId = collections[0].id;
      if (activeTab === 'collection') loadCollectionReport(selectedColId);
    }
    if (childOptions.length > 0) selectedChildId = childOptions[0].id;
    if (classes.length > 0) selectedClassId = classes[0].id;
    if (activeTab === 'child' && selectedChildId) loadChildReport(selectedChildId);
    if (activeTab === 'class' && selectedClassId) loadClassReport(selectedClassId);
  }

  async function loadCollectionReport(id: string) {
    if (!id) return;
    loading = true;
    error = null;
    try {
      colReport = await api.reports.getCollection(id);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd generowania raportu zbiórki';
    } finally {
      loading = false;
    }
  }

  async function loadChildReport(id: string) {
    if (!id) return;
    loading = true;
    error = null;
    try {
      childReport = await api.reports.getChild(id);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd generowania raportu dziecka';
    } finally {
      loading = false;
    }
  }

  async function loadClassReport(id: string) {
    if (!id) return;
    loading = true;
    error = null;
    try {
      classReport = await api.reports.getClass(id);
    } catch (e: unknown) {
      error = (e as Error).message || 'Błąd generowania raportu klasy';
    } finally {
      loading = false;
    }
  }

  function handleTabChange(tab: ReportTab) {
    activeTab = tab;
    if (tab === 'collection' && selectedColId) loadCollectionReport(selectedColId);
    else if (tab === 'child' && selectedChildId) loadChildReport(selectedChildId);
    else if (tab === 'class' && selectedClassId) loadClassReport(selectedClassId);
  }

  function triggerPrint() {
    window.print();
  }

  function exportCSV() {
    let csvContent = 'data:text/csv;charset=utf-8,';
    let filename = `raport_${activeTab}_${Date.now()}.csv`;

    if (activeTab === 'collection' && colReport) {
      csvContent += `Raport Zbiorki: ${colReport.title}\r\n`;
      csvContent += `Klasa: ${colReport.class_name}, Skarbnik: ${colReport.treasurer}, IBAN: ${colReport.iban}\r\n`;
      csvContent += `Stawka na dziecko: ${colReport.amount_per_child} PLN, Zebrano lacznie: ${colReport.total_collected} PLN, Wyplaty: ${colReport.total_payouts} PLN, Saldo: ${colReport.current_balance} PLN\r\n\r\n`;
      csvContent += `Dziecko;Rodzic;Wplacono (PLN);Wymagane (PLN);Pozostalo (PLN);Status\r\n`;
      colReport.items.forEach((it) => {
        csvContent += `${it.child_name};${it.parent_name};${it.paid_amount};${it.required_amount};${it.remaining_amount};${it.settled ? 'Oplacone' : 'Nieoplacone'}\r\n`;
      });
    } else if (activeTab === 'child' && childReport) {
      csvContent += `Raport Finansowy Dziecka: ${childReport.first_name} ${childReport.last_name}\r\n`;
      csvContent += `Rodzic: ${childReport.parent_name}, Data urodzenia: ${childReport.birth_date}\r\n`;
      csvContent += `Wymagane lacznie: ${childReport.total_required} PLN, Wplacono lacznie: ${childReport.total_paid} PLN, Pozostalo: ${childReport.total_remaining} PLN\r\n\r\n`;
      csvContent += `Zbiorka;Klasa;Wymagane (PLN);Wplacono (PLN);Status\r\n`;
      childReport.collections.forEach((c) => {
        csvContent += `${c.title};${c.class_name};${c.required_amount};${c.paid_amount};${c.is_settled ? 'Rozliczone' : 'Nierozliczone'}\r\n`;
      });
    } else if (activeTab === 'class' && classReport) {
      csvContent += `Raport Klasy: ${classReport.class_name}\r\n`;
      csvContent += `Szkola: ${classReport.school_name || ''}, Skarbnik: ${classReport.treasurer}, Liczba dzieci: ${classReport.total_children}\r\n`;
      csvContent += `Wplywy lacznie: ${classReport.overall_collected} PLN, Wyplaty lacznie: ${classReport.overall_payouts} PLN, Saldo klasowe: ${classReport.overall_balance} PLN\r\n\r\n`;
      csvContent += `Zbiorka;Stawka / dziecko;Zebrano (PLN);Wyplacono (PLN);Faktury (PLN);Saldo zbiorki (PLN);Status\r\n`;
      classReport.collections.forEach((c) => {
        csvContent += `${c.title};${c.amount_per_child};${c.total_collected};${c.total_payouts};${c.total_invoices};${c.current_balance};${c.is_closed ? 'Zamknieta' : 'Aktywna'}\r\n`;
      });
    }

    const encodedUri = encodeURI(csvContent);
    const link = document.createElement('a');
    link.setAttribute('href', encodedUri);
    link.setAttribute('download', filename);
    document.body.appendChild(link);
    link.click();
    document.body.removeChild(link);
  }
</script>

<div class="space-y-6">
  <!-- Header with Print & Export buttons -->
  <div class="flex flex-col sm:flex-row sm:items-center justify-between gap-4 print:hidden">
    <div>
      <h1 class="text-3xl font-bold text-slate-900">Raporty
      </h1>
      <p class="text-xs text-slate-500 mt-1">
        Zestawienia finansowe zbiórek, rozliczenia wpłat uczniów oraz podsumowania klasowe z opcją druku i eksportu CSV.
      </p>
    </div>

    <div class="flex items-center gap-2.5 self-start sm:self-auto">
      <button
        onclick={exportCSV}
        class="px-3.5 py-2 bg-slate-50 hover:bg-slate-100 text-slate-800 border border-slate-200 text-xs font-semibold flex items-center gap-1.5 transition-colors"
      >
        <Download class="w-4 h-4 text-emerald-600" />
        Eksportuj CSV
      </button>

      <button
        onclick={triggerPrint}
        class="px-4 py-2 bg-emerald-600 hover:bg-emerald-500 text-white text-xs font-semibold flex items-center gap-1.5 transition-colors"
      >
        <Printer class="w-4 h-4" />
        Drukuj / Zapisz PDF
      </button>
    </div>
  </div>

  <!-- Tabs Navigation -->
  <div class="flex bg-white border border-slate-200 p-1.5 gap-1.5 overflow-x-auto print:hidden">
    <button
      onclick={() => handleTabChange('collection')}
      class="px-4 py-2 text-xs font-semibold transition-colors flex items-center gap-2 whitespace-nowrap {activeTab === 'collection' ? 'bg-emerald-600 text-white' : 'text-slate-500 hover:text-slate-900 hover:bg-slate-100'}"
    >
      <CircleDollarSign class="w-4 h-4" />
      Zbiórka
    </button>

    <button
      onclick={() => handleTabChange('child')}
      class="px-4 py-2 text-xs font-semibold transition-colors flex items-center gap-2 whitespace-nowrap {activeTab === 'child' ? 'bg-emerald-600 text-white' : 'text-slate-500 hover:text-slate-900 hover:bg-slate-100'}"
    >
      <Users class="w-4 h-4" />
      Raport Dziecka
    </button>

    <button
      onclick={() => handleTabChange('class')}
      class="px-4 py-2 text-xs font-semibold transition-colors flex items-center gap-2 whitespace-nowrap {activeTab === 'class' ? 'bg-emerald-600 text-white' : 'text-slate-500 hover:text-slate-900 hover:bg-slate-100'}"
    >
      <GraduationCap class="w-4 h-4" />
      Raport Klasy
    </button>

  </div>

  {#if error}
    <div class="p-3.5 bg-rose-50 border border-rose-200 text-rose-600 text-xs flex items-center gap-2 print:hidden">
      <AlertCircle class="w-4 h-4 shrink-0" />
      <span>{error}</span>
    </div>
  {/if}

  <!-- Report Content Container (styled for both screen and print) -->
  <div class="bg-white border border-slate-200 p-6 sm:p-8 print:bg-white print:border-none print:p-0 print:text-black space-y-6">
    <!-- Header of print document -->
    <div class="hidden print:block border-b-2 border-black pb-4 mb-4">
      <h1 class="text-2xl font-bold">SchoolMoney – raport</h1>
      <p class="text-xs text-gray-600">Wygenerowano: {new Date().toLocaleString('pl-PL')}</p>
    </div>

    <!-- Tab 1: Collection Report -->
    {#if activeTab === 'collection'}
      <!-- Select Collection (screen only) -->
      <div class="flex items-center gap-3 print:hidden">
        <label for="rep-select-col" class="text-xs font-semibold text-slate-600">Wybierz zbiórkę:</label>
        <select
          id="rep-select-col"
          bind:value={selectedColId}
          onchange={() => loadCollectionReport(selectedColId)}
          class="px-3 py-2 bg-slate-50 border border-slate-200 text-xs text-slate-900 focus:outline-none focus:border-indigo-500"
        >
          {#each collections as col}
            <option value={col.id}>{col.title} ({col.class_name})</option>
          {/each}
        </select>
      </div>

      {#if loading}
        <div class="text-center py-12 text-slate-500 text-xs">Ładowanie…</div>
      {:else if colReport}
        <div class="space-y-6">
          <div class="border-b border-slate-200 print:border-gray-300 pb-4">
            <h2 class="text-xl font-bold text-slate-900 print:text-black">{colReport.title}</h2>
            <div class="text-xs text-purple-600 print:text-gray-700 font-semibold mt-1">
              Klasa: {colReport.class_name} • Skarbnik: {colReport.treasurer}
            </div>
            <div class="text-xs text-slate-500 print:text-gray-600 font-mono mt-1">
              Rachunek IBAN zbiórki: {colReport.iban}
            </div>
          </div>

          <!-- Cards Summary -->
          <div class="grid grid-cols-2 sm:grid-cols-4 gap-3">
            <div class="p-4 bg-slate-50 print:border print:border-gray-300 print:bg-gray-50 border border-slate-200">
              <span class="text-[10px] text-slate-500 print:text-gray-600 block">Stawka na dziecko:</span>
              <div class="text-lg font-bold text-emerald-600 print:text-black mt-1">{zl(colReport.amount_per_child)}</div>
            </div>
            <div class="p-4 bg-slate-50 print:border print:border-gray-300 print:bg-gray-50 border border-slate-200">
              <span class="text-[10px] text-slate-500 print:text-gray-600 block">Liczba dzieci w klasie:</span>
              <div class="text-lg font-bold text-slate-900 print:text-black mt-1">{colReport.total_children}</div>
            </div>
            <div class="p-4 bg-slate-50 print:border print:border-gray-300 print:bg-gray-50 border border-slate-200">
              <span class="text-[10px] text-slate-500 print:text-gray-600 block">Zebrano łącznie:</span>
              <div class="text-lg font-bold text-emerald-600 print:text-black mt-1">{zl(colReport.total_collected)}</div>
            </div>
            <div class="p-4 bg-slate-50 print:border print:border-gray-300 print:bg-gray-50 border border-slate-200">
              <span class="text-[10px] text-slate-500 print:text-gray-600 block">Na subkoncie:</span>
              <div class="text-lg font-bold text-slate-900 print:text-black mt-1">{zl(colReport.current_balance)}</div>
            </div>
          </div>

          <!-- Table of payments per child -->
          <div class="overflow-x-auto border border-slate-200 print:border-gray-300">
            <table class="w-full text-left text-xs">
              <thead>
                <tr class="bg-slate-50 print:bg-gray-100 text-slate-500 print:text-gray-700 text-[10px] border-b border-slate-200 print:border-gray-300">
                  <th class="py-2.5 px-3">Dziecko</th>
                  <th class="py-2.5 px-3">Rodzic</th>
                  <th class="py-2.5 px-3 text-right">Wpłacono</th>
                  <th class="py-2.5 px-3 text-right">Wymagane</th>
                  <th class="py-2.5 px-3 text-right">Do zapłaty</th>
                  <th class="py-2.5 px-3 text-center">Status</th>
                </tr>
              </thead>
              <tbody class="divide-y divide-slate-100 print:divide-gray-200">
                {#each colReport.items as it}
                  <tr class="hover:bg-slate-100 print:hover:bg-transparent">
                    <td class="py-2.5 px-3 font-semibold text-slate-900 print:text-black">{it.child_name}</td>
                    <td class="py-2.5 px-3 text-slate-600 print:text-gray-700">{it.parent_name}</td>
                    <td class="py-2.5 px-3 text-right tabular-nums font-bold text-emerald-600 print:text-black">{zl(it.paid_amount)}</td>
                    <td class="py-2.5 px-3 text-right tabular-nums text-slate-500 print:text-gray-600">{zl(it.required_amount)}</td>
                    <td class="py-2.5 px-3 text-right tabular-nums text-amber-600 print:text-black">{zl(it.remaining_amount)}</td>
                    <td class="py-2.5 px-3 text-center">
                      {#if it.settled}
                        <span class="px-2 py-0.5 text-[10px] font-bold bg-emerald-50 text-emerald-600 print:text-green-800 border border-emerald-200">
                          Opłacone
                        </span>
                      {:else}
                        <span class="px-2 py-0.5 text-[10px] font-bold bg-amber-50 text-amber-600 print:text-amber-800 border border-amber-200">
                          Zaległość
                        </span>
                      {/if}
                    </td>
                  </tr>
                {/each}
              </tbody>
            </table>
          </div>
        </div>
      {/if}

    <!-- Tab 2: Child Report -->
    {:else if activeTab === 'child'}
      <div class="flex items-center gap-3 print:hidden">
        <label for="rep-select-child" class="text-xs font-semibold text-slate-600">Wybierz dziecko:</label>
        <select
          id="rep-select-child"
          bind:value={selectedChildId}
          onchange={() => loadChildReport(selectedChildId)}
          class="px-3 py-2 bg-slate-50 border border-slate-200 text-xs text-slate-900 focus:outline-none focus:border-indigo-500"
        >
          {#each childOptions as ch (ch.id)}
            <option value={ch.id}>{ch.first_name} {ch.last_name} ({ch.label})</option>
          {/each}
        </select>
      </div>

      {#if loading}
        <div class="text-center py-12 text-slate-500 text-xs">Ładowanie…</div>
      {:else if childReport}
        <div class="space-y-6">
          <div class="border-b border-slate-200 print:border-gray-300 pb-4">
            <h2 class="text-xl font-bold text-slate-900 print:text-black">{childReport.first_name} {childReport.last_name}</h2>
            <div class="text-xs text-slate-500 print:text-gray-700 mt-1">
              Rodzic: {childReport.parent_name} • Data urodzenia: {childReport.birth_date}
            </div>
          </div>

          <div class="grid grid-cols-1 sm:grid-cols-3 gap-3">
            <div class="p-4 bg-slate-50 print:border print:border-gray-300 print:bg-gray-50 border border-slate-200">
              <span class="text-[10px] text-slate-500 print:text-gray-600 block">Suma wymaganych składek:</span>
              <div class="text-xl font-bold text-slate-900 print:text-black mt-1">{zl(childReport.total_required)}</div>
            </div>
            <div class="p-4 bg-slate-50 print:border print:border-gray-300 print:bg-gray-50 border border-slate-200">
              <span class="text-[10px] text-slate-500 print:text-gray-600 block">Suma wpłacona:</span>
              <div class="text-xl font-bold text-emerald-600 print:text-black mt-1">{zl(childReport.total_paid)}</div>
            </div>
            <div class="p-4 bg-slate-50 print:border print:border-gray-300 print:bg-gray-50 border border-slate-200">
              <span class="text-[10px] text-slate-500 print:text-gray-600 block">Pozostało do zapłaty:</span>
              <div class="text-xl font-bold text-amber-600 print:text-black mt-1">{zl(childReport.total_remaining)}</div>
            </div>
          </div>

          <div class="overflow-x-auto border border-slate-200 print:border-gray-300">
            <table class="w-full text-left text-xs">
              <thead>
                <tr class="bg-slate-50 print:bg-gray-100 text-slate-500 print:text-gray-700 text-[10px] border-b border-slate-200 print:border-gray-300">
                  <th class="py-2.5 px-3">Zbiórka</th>
                  <th class="py-2.5 px-3">Klasa</th>
                  <th class="py-2.5 px-3 text-right">Wymagana kwota</th>
                  <th class="py-2.5 px-3 text-right">Wpłacono</th>
                  <th class="py-2.5 px-3 text-center">Status</th>
                </tr>
              </thead>
              <tbody class="divide-y divide-slate-100 print:divide-gray-200">
                {#each childReport.collections as c}
                  <tr>
                    <td class="py-2.5 px-3 font-semibold text-slate-900 print:text-black">{c.title}</td>
                    <td class="py-2.5 px-3 text-slate-600 print:text-gray-700">{c.class_name}</td>
                    <td class="py-2.5 px-3 text-right tabular-nums text-slate-500 print:text-gray-600">{zl(c.required_amount)}</td>
                    <td class="py-2.5 px-3 text-right tabular-nums font-bold text-emerald-600 print:text-black">{zl(c.paid_amount)}</td>
                    <td class="py-2.5 px-3 text-center">
                      {#if c.is_settled}
                        <span class="px-2 py-0.5 text-[10px] font-bold bg-emerald-50 text-emerald-600 print:text-green-800 border border-emerald-200">
                          Rozliczone
                        </span>
                      {:else}
                        <span class="px-2 py-0.5 text-[10px] font-bold bg-amber-50 text-amber-600 print:text-amber-800 border border-amber-200">
                          Do zapłaty
                        </span>
                      {/if}
                    </td>
                  </tr>
                {/each}
              </tbody>
            </table>
          </div>
        </div>
      {/if}

    <!-- Tab 3: Class Report -->
    {:else if activeTab === 'class'}
      <div class="flex items-center gap-3 print:hidden">
        <label for="rep-select-class" class="text-xs font-semibold text-slate-600">Wybierz klasę:</label>
        <select
          id="rep-select-class"
          bind:value={selectedClassId}
          onchange={() => loadClassReport(selectedClassId)}
          class="px-3 py-2 bg-slate-50 border border-slate-200 text-xs text-slate-900 focus:outline-none focus:border-indigo-500"
        >
          {#each classes as cl}
            <option value={cl.id}>{cl.name} ({cl.school_name || 'Szkoła'})</option>
          {/each}
        </select>
      </div>

      {#if loading}
        <div class="text-center py-12 text-slate-500 text-xs">Ładowanie…</div>
      {:else if classReport}
        <div class="space-y-6">
          <div class="border-b border-slate-200 print:border-gray-300 pb-4">
            <h2 class="text-xl font-bold text-slate-900 print:text-black">{classReport.class_name}</h2>
            <div class="text-xs text-purple-600 print:text-gray-700 font-semibold mt-1">
              Skarbnik: {classReport.treasurer} • Liczba dzieci w klasie: {classReport.total_children}
            </div>
          </div>

          <div class="grid grid-cols-2 sm:grid-cols-4 gap-3">
            <div class="p-4 bg-slate-50 print:border print:border-gray-300 print:bg-gray-50 border border-slate-200">
              <span class="text-[10px] text-slate-500 print:text-gray-600 block">Wpłaty:</span>
              <div class="text-lg font-bold text-emerald-600 print:text-black mt-1">{zl(classReport.overall_collected)}</div>
            </div>
            <div class="p-4 bg-slate-50 print:border print:border-gray-300 print:bg-gray-50 border border-slate-200">
              <span class="text-[10px] text-slate-500 print:text-gray-600 block">Wypłaty skarbnika:</span>
              <div class="text-lg font-bold text-purple-600 print:text-black mt-1">{zl(classReport.overall_payouts)}</div>
            </div>
            <div class="p-4 bg-slate-50 print:border print:border-gray-300 print:bg-gray-50 border border-slate-200">
              <span class="text-[10px] text-slate-500 print:text-gray-600 block">Faktury za zakupy:</span>
              <div class="text-lg font-bold text-slate-900 print:text-black mt-1">{zl(classReport.overall_invoices)}</div>
            </div>
            <div class="p-4 bg-slate-50 print:border print:border-gray-300 print:bg-gray-50 border border-slate-200">
              <span class="text-[10px] text-slate-500 print:text-gray-600 block">Saldo zbiórek:</span>
              <div class="text-lg font-bold text-slate-900 print:text-black mt-1">{zl(classReport.overall_balance)}</div>
            </div>
          </div>

          <div class="overflow-x-auto border border-slate-200 print:border-gray-300">
            <table class="w-full text-left text-xs">
              <thead>
                <tr class="bg-slate-50 print:bg-gray-100 text-slate-500 print:text-gray-700 text-[10px] border-b border-slate-200 print:border-gray-300">
                  <th class="py-2.5 px-3">Zbiórka</th>
                  <th class="py-2.5 px-3 text-right">Stawka / dziecko</th>
                  <th class="py-2.5 px-3 text-right">Wpływy</th>
                  <th class="py-2.5 px-3 text-right">Wypłaty</th>
                  <th class="py-2.5 px-3 text-right">Faktury</th>
                  <th class="py-2.5 px-3 text-right">Saldo</th>
                  <th class="py-2.5 px-3 text-center">Stan</th>
                </tr>
              </thead>
              <tbody class="divide-y divide-slate-100 print:divide-gray-200">
                {#each classReport.collections as c}
                  <tr>
                    <td class="py-2.5 px-3 font-semibold text-slate-900 print:text-black">{c.title}</td>
                    <td class="py-2.5 px-3 text-right tabular-nums text-slate-500 print:text-gray-600">{zl(c.amount_per_child)}</td>
                    <td class="py-2.5 px-3 text-right tabular-nums text-emerald-600 print:text-black">{zl(c.total_collected)}</td>
                    <td class="py-2.5 px-3 text-right tabular-nums text-purple-600 print:text-black">{zl(c.total_payouts)}</td>
                    <td class="py-2.5 px-3 text-right tabular-nums text-slate-600 print:text-gray-700">{zl(c.total_invoices)}</td>
                    <td class="py-2.5 px-3 text-right tabular-nums font-bold text-slate-900 print:text-black">{zl(c.current_balance)}</td>
                    <td class="py-2.5 px-3 text-center">
                      {#if c.is_closed}
                        <span class="px-2 py-0.5 text-[10px] font-bold bg-purple-50 text-purple-600 print:text-purple-800 border border-purple-200">
                          Zamknięta
                        </span>
                      {:else}
                        <span class="px-2 py-0.5 text-[10px] font-bold bg-emerald-50 text-emerald-600 print:text-green-800 border border-emerald-200">
                          Aktywna
                        </span>
                      {/if}
                    </td>
                  </tr>
                {/each}
              </tbody>
            </table>
          </div>
        </div>
      {/if}

    {/if}
  </div>
</div>
