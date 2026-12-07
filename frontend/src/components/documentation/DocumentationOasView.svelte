<script lang="ts">
  import { onMount } from 'svelte';
  import { router } from '../../lib/router.svelte';
  import { api } from '../../lib/api/schoolmoney';
  import {
    ArrowLeft,
    FileCode,
    Download,
    Copy,
    Check,
    Search,
    RefreshCw,
    ExternalLink,
    ChevronDown,
    ChevronRight
  } from 'lucide-svelte';

  let specData = $state<any>(null);
  let loading = $state<boolean>(true);
  let error = $state<string | null>(null);
  let searchQuery = $state<string>('');
  let selectedTag = $state<string>('All');
  let copied = $state<boolean>(false);
  let activeTab = $state<'explorer' | 'raw'>('explorer');
  let expandedEndpoints = $state<Record<string, boolean>>({});

  onMount(async () => {
    await fetchSpec();
  });

  async function fetchSpec() {
    loading = true;
    error = null;
    try {
      const data = await api.documentation.getSpecification();
      specData = data;
    } catch (err: unknown) {
      error = 'Nie udało się pobrać specyfikacji OpenAPI z serwera (/api/v1/specification).';
    } finally {
      loading = false;
    }
  }

  const endpointList = $derived.by(() => {
    if (!specData || !specData.paths) return [];
    const list: Array<{
      path: string;
      method: string;
      tag: string;
      summary: string;
      description: string;
      parameters: any[];
      requestBody: any;
      responses: Record<string, any>;
    }> = [];

    for (const [pathKey, pathItem] of Object.entries<any>(specData.paths)) {
      if (!pathItem || typeof pathItem !== 'object') continue;
      for (const method of ['get', 'post', 'put', 'delete', 'patch']) {
        const op = pathItem[method];
        if (op) {
          const tag = (op.tags && op.tags[0]) || 'General';
          list.push({
            path: pathKey,
            method: method.toUpperCase(),
            tag,
            summary: op.summary || '',
            description: op.description || '',
            parameters: op.parameters || [],
            requestBody: op.requestBody || null,
            responses: op.responses || {},
          });
        }
      }
    }
    return list;
  });

  const availableTags = $derived.by(() => {
    const set = new Set<string>();
    for (const ep of endpointList) {
      if (ep.tag) set.add(ep.tag);
    }
    return ['All', ...Array.from(set).sort()];
  });

  const filteredEndpoints = $derived.by(() => {
    return endpointList.filter((ep) => {
      const matchTag = selectedTag === 'All' || ep.tag === selectedTag;
      const query = searchQuery.trim().toLowerCase();
      const matchQuery =
        !query ||
        ep.path.toLowerCase().includes(query) ||
        ep.summary.toLowerCase().includes(query) ||
        ep.method.toLowerCase().includes(query);
      return matchTag && matchQuery;
    });
  });

  function toggleEndpoint(key: string) {
    expandedEndpoints[key] = !expandedEndpoints[key];
  }

  function copyJson() {
    if (!specData) return;
    navigator.clipboard.writeText(JSON.stringify(specData, null, 2));
    copied = true;
    setTimeout(() => (copied = false), 2000);
  }

  function downloadJson() {
    if (!specData) return;
    const blob = new Blob([JSON.stringify(specData, null, 2)], { type: 'application/json' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = 'SchoolMoney_API_1.0.0.json';
    a.click();
    URL.revokeObjectURL(url);
  }

  function methodColor(method: string): string {
    switch (method) {
      case 'GET':
        return 'bg-emerald-100 text-emerald-800 border-emerald-300';
      case 'POST':
        return 'bg-indigo-100 text-indigo-800 border-indigo-300';
      case 'PUT':
        return 'bg-amber-100 text-amber-800 border-amber-300';
      case 'DELETE':
        return 'bg-rose-100 text-rose-800 border-rose-300';
      default:
        return 'bg-slate-100 text-slate-800 border-slate-300';
    }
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
        <span class="text-slate-900 font-semibold">Specyfikacja OAS</span>
      </div>
      <h1 class="text-2xl sm:text-3xl font-bold text-slate-900 flex items-center gap-2.5">
        <FileCode class="w-7 h-7 text-indigo-600" />
        Specyfikacja REST API (OpenAPI 3.0)
      </h1>
      <p class="text-xs text-slate-600">
        Zarządzanie sesją, portfelem, klasami, uczniami, zbiórkami oraz panelem administratora.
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
        href="/api/v1/specification"
        target="_blank"
        rel="noopener noreferrer"
        class="px-3 py-1.5 bg-indigo-600 hover:bg-indigo-700 text-white text-xs font-semibold flex items-center gap-1.5 transition-colors"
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
        ? 'border-indigo-600 text-indigo-600'
        : 'border-transparent text-slate-500 hover:text-slate-800'}"
    >
      Eksplorator endpointów ({endpointList.length})
    </button>
    <button
      type="button"
      onclick={() => (activeTab = 'raw')}
      class="pb-3 text-sm font-semibold border-b-2 transition-colors {activeTab === 'raw'
        ? 'border-indigo-600 text-indigo-600'
        : 'border-transparent text-slate-500 hover:text-slate-800'}"
    >
      Surowa specyfikacja JSON
    </button>
  </div>

  {#if loading}
    <div class="py-16 text-center text-slate-500 text-sm flex items-center justify-center gap-2">
      <RefreshCw class="w-5 h-5 animate-spin text-indigo-600" />
      <span>Ładowanie specyfikacji API...</span>
    </div>
  {:else if error}
    <div class="p-4 bg-rose-50 border border-rose-200 text-rose-700 text-sm">
      {error}
    </div>
  {:else if activeTab === 'explorer'}
    <!-- Search & Filter Controls -->
    <div class="bg-white border border-slate-200 p-4 space-y-3">
      <div class="flex flex-col sm:flex-row gap-3">
        <div class="relative flex-1">
          <input
            type="text"
            bind:value={searchQuery}
            placeholder="Szukaj endpointu lub opisu (np. /api/v1/collections, auth, payment)..."
            class="w-full pl-9 pr-3 py-2 bg-slate-50 border border-slate-200 text-xs text-slate-900 focus:outline-none focus:border-indigo-500"
          />
          <Search class="w-4 h-4 text-slate-400 absolute left-3 top-2.5" />
        </div>
      </div>

      <!-- Tag Filters -->
      <div class="flex flex-wrap gap-1.5 pt-1">
        {#each availableTags as tag}
          <button
            type="button"
            onclick={() => (selectedTag = tag)}
            class="px-2.5 py-1 text-xs border transition-colors {selectedTag === tag
              ? 'bg-indigo-600 text-white border-indigo-600 font-semibold'
              : 'bg-slate-50 text-slate-600 border-slate-200 hover:border-slate-300'}"
          >
            {tag}
          </button>
        {/each}
      </div>
    </div>

    <!-- Endpoint Cards List -->
    <div class="space-y-3">
      {#if filteredEndpoints.length === 0}
        <div class="p-8 text-center text-slate-500 bg-white border border-slate-200 text-sm">
          Brak endpointów spełniających podane kryteria wyszukiwania.
        </div>
      {:else}
        {#each filteredEndpoints as ep (ep.method + ep.path)}
          {@const key = ep.method + ep.path}
          {@const isExpanded = !!expandedEndpoints[key]}
          <div class="bg-white border border-slate-200 hover:border-slate-300 transition-colors">
            <!-- Header Clickable -->
            <button
              type="button"
              onclick={() => toggleEndpoint(key)}
              class="w-full p-4 flex flex-col sm:flex-row sm:items-center justify-between gap-3 text-left hover:bg-slate-50/60 transition-colors"
            >
              <div class="flex items-center gap-3 flex-wrap">
                <span
                  class="px-2.5 py-1 text-xs font-bold border font-mono tracking-wider {methodColor(ep.method)}"
                >
                  {ep.method}
                </span>
                <span class="font-mono text-sm font-semibold text-slate-900">{ep.path}</span>
                {#if ep.summary}
                  <span class="text-xs text-slate-500 hidden md:inline">— {ep.summary}</span>
                {/if}
              </div>
              <div class="flex items-center gap-2 shrink-0 text-xs text-slate-500">
                <span class="px-2 py-0.5 bg-slate-100 border border-slate-200 text-[11px] font-medium">{ep.tag}</span>
                {#if isExpanded}
                  <ChevronDown class="w-4 h-4 text-slate-400" />
                {:else}
                  <ChevronRight class="w-4 h-4 text-slate-400" />
                {/if}
              </div>
            </button>

            <!-- Expanded Details -->
            {#if isExpanded}
              <div class="p-4 border-t border-slate-200 bg-slate-50/40 space-y-4 text-xs">
                {#if ep.description}
                  <div>
                    <h4 class="font-bold text-slate-700 uppercase tracking-wider text-[10px] mb-1">Opis</h4>
                    <p class="text-slate-600 leading-relaxed">{ep.description}</p>
                  </div>
                {/if}

                <!-- Parameters -->
                {#if ep.parameters && ep.parameters.length > 0}
                  <div>
                    <h4 class="font-bold text-slate-700 uppercase tracking-wider text-[10px] mb-1.5">Parametry żądania</h4>
                    <div class="overflow-x-auto border border-slate-200 bg-white">
                      <table class="w-full text-left text-xs">
                        <thead class="bg-slate-50 border-b border-slate-200 text-slate-600 text-[11px]">
                          <tr>
                            <th class="p-2">Nazwa</th>
                            <th class="p-2">Typ</th>
                            <th class="p-2">Lokalizacja</th>
                            <th class="p-2">Wymagany</th>
                            <th class="p-2">Opis</th>
                          </tr>
                        </thead>
                        <tbody>
                          {#each ep.parameters as param}
                            <tr class="border-b border-slate-100 last:border-0">
                              <td class="p-2 font-mono font-semibold text-indigo-700">{param.name}</td>
                              <td class="p-2 font-mono text-slate-600">{param.schema?.type || 'string'}</td>
                              <td class="p-2 text-slate-500">{param.in}</td>
                              <td class="p-2">
                                {#if param.required}
                                  <span class="text-rose-600 font-bold">Tak</span>
                                {:else}
                                  <span class="text-slate-400">Nie</span>
                                {/if}
                              </td>
                              <td class="p-2 text-slate-600">{param.description || '-'}</td>
                            </tr>
                          {/each}
                        </tbody>
                      </table>
                    </div>
                  </div>
                {/if}

                <!-- Request Body -->
                {#if ep.requestBody}
                  <div>
                    <h4 class="font-bold text-slate-700 uppercase tracking-wider text-[10px] mb-1">Ciało żądania (Request Body)</h4>
                    <div class="p-3 bg-white border border-slate-200 font-mono text-[11px] text-slate-800 overflow-x-auto">
                      <pre>{JSON.stringify(ep.requestBody, null, 2)}</pre>
                    </div>
                  </div>
                {/if}

                <!-- Responses -->
                {#if ep.responses}
                  <div>
                    <h4 class="font-bold text-slate-700 uppercase tracking-wider text-[10px] mb-1.5">Odpowiedzi HTTP</h4>
                    <div class="overflow-x-auto border border-slate-200 bg-white">
                      <table class="w-full text-left text-xs">
                        <thead class="bg-slate-50 border-b border-slate-200 text-slate-600 text-[11px]">
                          <tr>
                            <th class="p-2 w-20">Kod</th>
                            <th class="p-2">Opis</th>
                          </tr>
                        </thead>
                        <tbody>
                          {#each Object.entries(ep.responses) as [code, resp]}
                            <tr class="border-b border-slate-100 last:border-0">
                              <td class="p-2 font-mono font-bold {code.startsWith('2') ? 'text-emerald-700' : 'text-slate-700'}">
                                {code}
                              </td>
                              <td class="p-2 text-slate-600">{resp.description || 'Brak opisu'}</td>
                            </tr>
                          {/each}
                        </tbody>
                      </table>
                    </div>
                  </div>
                {/if}
              </div>
            {/if}
          </div>
        {/each}
      {/if}
    </div>
  {:else}
    <!-- Raw JSON view -->
    <div class="bg-slate-900 border border-slate-800 p-4 font-mono text-xs text-slate-200 overflow-x-auto max-h-[700px]">
      <pre>{JSON.stringify(specData, null, 2)}</pre>
    </div>
  {/if}
</div>
