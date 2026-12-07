<script lang="ts">
  import { onMount } from 'svelte';
  import { router } from '../../lib/router.svelte';
  import { api } from '../../lib/api/schoolmoney';
  import {
    ArrowLeft,
    Database,
    Download,
    Copy,
    Check,
    Search,
    RefreshCw,
    ExternalLink,
    Table,
    Network,
    Key,
    Layers
  } from 'lucide-svelte';

  let schemaData = $state<any>(null);
  let loading = $state<boolean>(true);
  let error = $state<string | null>(null);
  let selectedTableName = $state<string>('users');
  let searchQuery = $state<string>('');
  let copied = $state<boolean>(false);
  let activeTab = $state<'explorer' | 'relationships' | 'raw'>('explorer');

  onMount(async () => {
    await fetchSchema();
  });

  async function fetchSchema() {
    loading = true;
    error = null;
    try {
      const data = await api.documentation.getDatabaseSchema();
      schemaData = data;
    } catch (err: unknown) {
      error = 'Nie udało się pobrać schematu bazy danych z serwera (/api/v1/database).';
    } finally {
      loading = false;
    }
  }

  const tables = $derived<any[]>(schemaData?.database?.tables ?? []);
  const relationships = $derived<any[]>(schemaData?.database?.relationships ?? []);
  const indexes = $derived<any[]>(schemaData?.database?.indexes ?? []);

  const filteredTables = $derived.by(() => {
    const q = searchQuery.trim().toLowerCase();
    if (!q) return tables;
    return tables.filter(
      (t) =>
        t.name.toLowerCase().includes(q) ||
        (t.comment && t.comment.toLowerCase().includes(q)) ||
        (t.fields && t.fields.some((f: any) => f.name.toLowerCase().includes(q)))
    );
  });

  const selectedTable = $derived.by(() => {
    return tables.find((t) => t.name === selectedTableName) ?? tables[0] ?? null;
  });

  const tableRelationships = $derived.by(() => {
    if (!selectedTable) return { outgoing: [], incoming: [] };
    const outgoing = relationships.filter((r) => r.table === selectedTable.name);
    const incoming = relationships.filter((r) => r.referenced_table === selectedTable.name);
    return { outgoing, incoming };
  });

  const tableIndexes = $derived.by(() => {
    if (!selectedTable) return [];
    return indexes.filter((idx) => idx.table === selectedTable.name);
  });

  function copyJson() {
    if (!schemaData) return;
    navigator.clipboard.writeText(JSON.stringify(schemaData, null, 2));
    copied = true;
    setTimeout(() => (copied = false), 2000);
  }

  function downloadJson() {
    if (!schemaData) return;
    const blob = new Blob([JSON.stringify(schemaData, null, 2)], { type: 'application/json' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = 'SchoolMoney_Database_1.0.0.json';
    a.click();
    URL.revokeObjectURL(url);
  }
</script>

<div class="space-y-6">
  <!-- Top Breadcrumb & Actions -->
  <div class="flex flex-col sm:flex-row sm:items-center justify-between gap-4 border-b border-slate-200 pb-5">
    <div class="space-y-1">
      <div class="flex items-center gap-2 text-xs text-slate-500">
        <button
          onclick={() => router.navigate('/documentation')}
          class="hover:text-indigo-600 flex items-center gap-1 font-medium underline"
        >
          <ArrowLeft class="w-3.5 h-3.5" />
          Dokumentacja
        </button>
        <span>/</span>
        <span class="text-slate-900 font-semibold">Schemat bazy danych</span>
      </div>
      <h1 class="text-2xl sm:text-3xl font-bold text-slate-900 flex items-center gap-2.5">
        <Database class="w-7 h-7 text-emerald-600" />
        Schemat bazy danych (DB Designer)
      </h1>
      <p class="text-xs text-slate-600">
        Relacyjna struktura PostgreSQL: 13 tabel, klucze główne i obce, subkonta bankowe, więzy spójności i indeksy.
      </p>
    </div>

    <div class="flex flex-wrap items-center gap-2">
      <button
        onclick={copyJson}
        class="px-3 py-1.5 bg-white border border-slate-300 hover:border-slate-400 text-slate-700 text-xs font-semibold flex items-center gap-1.5 transition-colors"
      >
        {#if copied}
          <Check class="w-4 h-4 text-emerald-600" />
          <span>Skopiowano</span>
        {:else}
          <Copy class="w-4 h-4 text-slate-500" />
          <span>Kopiuj JSON</span>
        {/if}
      </button>

      <button
        onclick={downloadJson}
        class="px-3 py-1.5 bg-white border border-slate-300 hover:border-slate-400 text-slate-700 text-xs font-semibold flex items-center gap-1.5 transition-colors"
      >
        <Download class="w-4 h-4 text-slate-500" />
        <span>Pobierz JSON</span>
      </button>

      <a
        href="/api/v1/database"
        target="_blank"
        rel="noopener noreferrer"
        class="px-3 py-1.5 bg-emerald-600 hover:bg-emerald-700 text-white text-xs font-semibold flex items-center gap-1.5 transition-colors"
      >
        <ExternalLink class="w-4 h-4" />
        <span>Endpoint API</span>
      </a>
    </div>
  </div>

  <!-- View Switcher Tabs -->
  <div class="flex items-center gap-4 border-b border-slate-200">
    <button
      type="button"
      onclick={() => (activeTab = 'explorer')}
      class="pb-3 text-sm font-semibold border-b-2 transition-colors {activeTab === 'explorer'
        ? 'border-emerald-600 text-emerald-600'
        : 'border-transparent text-slate-500 hover:text-slate-800'}"
    >
      Eksplorator tabel ({tables.length})
    </button>
    <button
      type="button"
      onclick={() => (activeTab = 'relationships')}
      class="pb-3 text-sm font-semibold border-b-2 transition-colors {activeTab === 'relationships'
        ? 'border-emerald-600 text-emerald-600'
        : 'border-transparent text-slate-500 hover:text-slate-800'}"
    >
      Wszystkie relacje ({relationships.length})
    </button>
    <button
      type="button"
      onclick={() => (activeTab = 'raw')}
      class="pb-3 text-sm font-semibold border-b-2 transition-colors {activeTab === 'raw'
        ? 'border-emerald-600 text-emerald-600'
        : 'border-transparent text-slate-500 hover:text-slate-800'}"
    >
      Surowy schemat DB Designer JSON
    </button>
  </div>

  {#if loading}
    <div class="py-16 text-center text-slate-500 text-sm flex items-center justify-center gap-2">
      <RefreshCw class="w-5 h-5 animate-spin text-emerald-600" />
      <span>Ładowanie schematu bazy danych...</span>
    </div>
  {:else if error}
    <div class="p-4 bg-rose-50 border border-rose-200 text-rose-700 text-sm">
      {error}
    </div>
  {:else if activeTab === 'explorer'}
    <!-- Explorer layout: Sidebar with tables + Main detail panel -->
    <div class="grid grid-cols-1 lg:grid-cols-4 gap-6">
      <!-- Tables Sidebar -->
      <div class="lg:col-span-1 space-y-3">
        <div class="relative">
          <input
            type="text"
            bind:value={searchQuery}
            placeholder="Szukaj tabeli..."
            class="w-full pl-8 pr-3 py-1.5 bg-white border border-slate-200 text-xs text-slate-900 focus:outline-none focus:border-emerald-500"
          />
          <Search class="w-3.5 h-3.5 text-slate-400 absolute left-2.5 top-2" />
        </div>

        <div class="bg-white border border-slate-200 divide-y divide-slate-100 max-h-[650px] overflow-y-auto">
          {#each filteredTables as t}
            <button
              type="button"
              onclick={() => (selectedTableName = t.name)}
              class="w-full text-left p-3 hover:bg-slate-50 transition-colors flex items-center justify-between {selectedTableName === t.name ? 'bg-emerald-50/70 border-l-4 border-l-emerald-600 font-bold' : ''}"
            >
              <div class="min-w-0">
                <span class="block font-mono text-xs text-slate-900 truncate">{t.name}</span>
                <span class="block text-[11px] text-slate-500 truncate">{t.fields?.length ?? 0} kolumn</span>
              </div>
            </button>
          {/each}
        </div>
      </div>

      <!-- Table Detail Panel -->
      <div class="lg:col-span-3 space-y-6">
        {#if selectedTable}
          <!-- Table Header -->
          <div class="bg-white border border-slate-200 p-6 space-y-2">
            <div class="flex items-center justify-between flex-wrap gap-2">
              <h2 class="text-xl font-bold font-mono text-slate-900 flex items-center gap-2">
                <Table class="w-5 h-5 text-emerald-600" />
                {selectedTable.name}
              </h2>
              <span class="px-2.5 py-0.5 text-xs font-semibold bg-emerald-50 text-emerald-700 border border-emerald-200">
                {selectedTable.fields?.length ?? 0} kolumn
              </span>
            </div>
            {#if selectedTable.comment}
              <p class="text-xs text-slate-600 leading-relaxed bg-slate-50 p-3 border border-slate-200">
                {selectedTable.comment}
              </p>
            {/if}
          </div>

          <!-- Fields / Columns Table -->
          <div class="bg-white border border-slate-200 p-6 space-y-3">
            <h3 class="text-sm font-bold text-slate-900 flex items-center gap-2">
              <Key class="w-4 h-4 text-emerald-600" />
              Kolumny tabeli
            </h3>
            <div class="overflow-x-auto border border-slate-200">
              <table class="w-full text-left text-xs">
                <thead class="bg-slate-50 border-b border-slate-200 text-slate-600 text-[11px]">
                  <tr>
                    <th class="p-2.5">Nazwa</th>
                    <th class="p-2.5">Typ SQL</th>
                    <th class="p-2.5 text-center">PK</th>
                    <th class="p-2.5 text-center">NN</th>
                    <th class="p-2.5 text-center">UK</th>
                    <th class="p-2.5">Domyślna</th>
                    <th class="p-2.5">Więzy / Check</th>
                    <th class="p-2.5">Opis</th>
                  </tr>
                </thead>
                <tbody class="divide-y divide-slate-100 font-sans">
                  {#each selectedTable.fields as f}
                    <tr class="hover:bg-slate-50/50 transition-colors">
                      <td class="p-2.5 font-mono font-semibold {f.primary_key ? 'text-indigo-700' : 'text-slate-900'}">
                        {f.name}
                      </td>
                      <td class="p-2.5 font-mono text-emerald-800 text-[11px] font-medium">{f.type}</td>
                      <td class="p-2.5 text-center">
                        {#if f.primary_key}
                          <span class="px-1.5 py-0.5 bg-indigo-100 text-indigo-800 font-bold text-[10px] rounded">PK</span>
                        {:else}
                          <span class="text-slate-300">-</span>
                        {/if}
                      </td>
                      <td class="p-2.5 text-center">
                        {#if f.not_null}
                          <span class="px-1.5 py-0.5 bg-slate-100 text-slate-700 font-semibold text-[10px] rounded">NN</span>
                        {:else}
                          <span class="text-slate-300">-</span>
                        {/if}
                      </td>
                      <td class="p-2.5 text-center">
                        {#if f.unique}
                          <span class="px-1.5 py-0.5 bg-amber-100 text-amber-800 font-semibold text-[10px] rounded">UK</span>
                        {:else}
                          <span class="text-slate-300">-</span>
                        {/if}
                      </td>
                      <td class="p-2.5 font-mono text-slate-500 text-[11px]">{f.default || '-'}</td>
                      <td class="p-2.5 font-mono text-rose-600 text-[11px]">{f.check_constraint || '-'}</td>
                      <td class="p-2.5 text-slate-600 text-[11px]">{f.comment || '-'}</td>
                    </tr>
                  {/each}
                </tbody>
              </table>
            </div>
          </div>

          <!-- Relationships & Foreign Keys -->
          {#if tableRelationships.outgoing.length > 0 || tableRelationships.incoming.length > 0}
            <div class="bg-white border border-slate-200 p-6 space-y-4">
              <h3 class="text-sm font-bold text-slate-900 flex items-center gap-2">
                <Network class="w-4 h-4 text-emerald-600" />
                Relacje i klucze obce
              </h3>

              {#if tableRelationships.outgoing.length > 0}
                <div class="space-y-2">
                  <span class="text-xs font-semibold text-slate-500 uppercase tracking-wider text-[10px]">
                    Klucze obce tej tabeli (Wychodzące)
                  </span>
                  <div class="space-y-1.5">
                    {#each tableRelationships.outgoing as rel}
                      <div class="p-3 bg-slate-50 border border-slate-200 text-xs flex flex-col sm:flex-row sm:items-center justify-between gap-2">
                        <div class="font-mono">
                          <span class="font-bold text-indigo-700">{rel.field}</span>
                          <span class="text-slate-400"> → </span>
                          <button
                            type="button"
                            onclick={() => (selectedTableName = rel.referenced_table)}
                            class="font-bold text-emerald-700 hover:underline"
                          >
                            {rel.referenced_table}.{rel.referenced_field}
                          </button>
                        </div>
                        <div class="text-[11px] text-slate-500">
                          ON DELETE: <strong class="text-slate-700">{rel.on_delete}</strong>
                          {#if rel.comment}
                            <span class="ml-2 italic">— {rel.comment}</span>
                          {/if}
                        </div>
                      </div>
                    {/each}
                  </div>
                </div>
              {/if}

              {#if tableRelationships.incoming.length > 0}
                <div class="space-y-2 pt-2">
                  <span class="text-xs font-semibold text-slate-500 uppercase tracking-wider text-[10px]">
                    Tabele odwołujące się do tej tabeli (Przychodzące)
                  </span>
                  <div class="space-y-1.5">
                    {#each tableRelationships.incoming as rel}
                      <div class="p-3 bg-slate-50 border border-slate-200 text-xs flex flex-col sm:flex-row sm:items-center justify-between gap-2">
                        <div class="font-mono">
                          <button
                            type="button"
                            onclick={() => (selectedTableName = rel.table)}
                            class="font-bold text-indigo-700 hover:underline"
                          >
                            {rel.table}.{rel.field}
                          </button>
                          <span class="text-slate-400"> → </span>
                          <span class="font-bold text-emerald-700">{selectedTable.name}.{rel.referenced_field}</span>
                        </div>
                        <div class="text-[11px] text-slate-500">
                          ON DELETE: <strong class="text-slate-700">{rel.on_delete}</strong>
                          {#if rel.comment}
                            <span class="ml-2 italic">— {rel.comment}</span>
                          {/if}
                        </div>
                      </div>
                    {/each}
                  </div>
                </div>
              {/if}
            </div>
          {/if}

          <!-- Indexes on Table -->
          {#if tableIndexes.length > 0}
            <div class="bg-white border border-slate-200 p-6 space-y-3">
              <h3 class="text-sm font-bold text-slate-900 flex items-center gap-2">
                <Layers class="w-4 h-4 text-emerald-600" />
                Indeksy wydajnościowe
              </h3>
              <div class="space-y-2">
                {#each tableIndexes as idx}
                  <div class="p-3 bg-slate-50 border border-slate-200 text-xs flex flex-col sm:flex-row sm:items-center justify-between gap-2">
                    <div class="font-mono">
                      <span class="font-bold text-slate-900">{idx.name}</span>
                      <span class="text-slate-500"> ({idx.columns.join(', ')})</span>
                      {#if idx.unique}
                        <span class="ml-2 px-1.5 py-0.5 bg-amber-100 text-amber-800 text-[10px] font-bold">UNIQUE</span>
                      {/if}
                    </div>
                    {#if idx.comment}
                      <div class="text-[11px] text-slate-500">{idx.comment}</div>
                    {/if}
                  </div>
                {/each}
              </div>
            </div>
          {/if}
        {/if}
      </div>
    </div>
  {:else if activeTab === 'relationships'}
    <!-- All Relationships View -->
    <div class="bg-white border border-slate-200 p-6 space-y-4">
      <h3 class="text-base font-bold text-slate-900">Zestawienie wszystkich relacji kluczy obcych (1:N i N:M)</h3>
      <div class="overflow-x-auto border border-slate-200">
        <table class="w-full text-left text-xs">
          <thead class="bg-slate-50 border-b border-slate-200 text-slate-600 text-[11px]">
            <tr>
              <th class="p-2.5">Nazwa więzu</th>
              <th class="p-2.5">Tabela źródłowa (FK)</th>
              <th class="p-2.5">Tabela nadrzędna (PK)</th>
              <th class="p-2.5">Kardynalność</th>
              <th class="p-2.5">ON DELETE</th>
              <th class="p-2.5">Opis relacji</th>
            </tr>
          </thead>
          <tbody class="divide-y divide-slate-100">
            {#each relationships as rel}
              <tr class="hover:bg-slate-50/50 transition-colors">
                <td class="p-2.5 font-mono text-slate-500 text-[11px]">{rel.name}</td>
                <td class="p-2.5 font-mono font-semibold text-indigo-700">{rel.table}.{rel.field}</td>
                <td class="p-2.5 font-mono font-semibold text-emerald-700">{rel.referenced_table}.{rel.referenced_field}</td>
                <td class="p-2.5 text-slate-600">{rel.cardinality || 'many_to_one'}</td>
                <td class="p-2.5 font-bold {rel.on_delete === 'CASCADE' ? 'text-rose-600' : rel.on_delete === 'RESTRICT' ? 'text-amber-700' : 'text-slate-600'}">
                  {rel.on_delete}
                </td>
                <td class="p-2.5 text-slate-600">{rel.comment || '-'}</td>
              </tr>
            {/each}
          </tbody>
        </table>
      </div>
    </div>
  {:else}
    <!-- Raw JSON view -->
    <div class="bg-slate-900 border border-slate-800 p-4 font-mono text-xs text-slate-200 overflow-x-auto max-h-[700px]">
      <pre>{JSON.stringify(schemaData, null, 2)}</pre>
    </div>
  {/if}
</div>
