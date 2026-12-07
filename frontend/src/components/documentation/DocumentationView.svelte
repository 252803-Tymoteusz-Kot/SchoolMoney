<script lang="ts">
  import { onMount } from 'svelte';
  import { router } from '../../lib/router.svelte';
  import { api } from '../../lib/api/schoolmoney';
  import { marked } from 'marked';
  import {
    FileCode,
    BookOpen,
    Database,
    ArrowRight,
    FileText,
    Layers,
    RefreshCw
  } from 'lucide-svelte';

  let renderedHtml = $state<string>('');
  let loadingDoc = $state<boolean>(true);
  let errorDoc = $state<string | null>(null);

  onMount(async () => {
    try {
      loadingDoc = true;
      const res = await api.documentation.getMarkdown();
      if (res && res.markdown) {
        renderedHtml = await marked.parse(res.markdown);
      }
    } catch (err: unknown) {
      errorDoc = 'Nie udało się pobrać pliku DOCUMENTATION.md z serwera.';
    } finally {
      loadingDoc = false;
    }
  });
</script>

<div class="space-y-8">
  <!-- Top Navigation & Header -->
  <div class="flex flex-col sm:flex-row sm:items-center justify-between gap-4 border-b border-slate-200 pb-6">
    <div>
      <div class="flex items-center gap-2 text-xs font-semibold uppercase tracking-wider text-indigo-600 mb-1">
        <Layers class="w-4 h-4" />
        Dokumentacja Projektu
      </div>
      <h1 class="text-3xl sm:text-4xl font-bold text-slate-900 tracking-tight">Dokumentacja techniczna</h1>
      <p class="text-sm text-slate-600 mt-1.5 max-w-2xl leading-relaxed">
        Kompleksowy opis systemu SchoolMoney: specyfikacja interfejsu REST API w standardzie OpenAPI 3.0,
        dokumentacja kodu źródłowego C23 generowana przez Doxygen oraz relacyjny schemat bazy PostgreSQL w formacie DB Designer.
      </p>
    </div>
  </div>

  <!-- 3 Interactive Tiles / Cards -->
  <section aria-label="Główne moduły dokumentacji" class="grid grid-cols-1 md:grid-cols-3 gap-6">
    <!-- Tile 1: OAS Specification -->
    <div
      role="button"
      tabindex="0"
      onclick={() => router.navigate('/documentation/specification')}
      onkeydown={(e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); router.navigate('/documentation/specification'); } }}
      class="group bg-white border border-slate-200 hover:border-indigo-500 hover:shadow-md transition-all p-6 flex flex-col justify-between cursor-pointer relative"
    >
      <div class="space-y-4">
        <div class="flex items-center justify-between">
          <div class="w-12 h-12 bg-indigo-50 text-indigo-600 flex items-center justify-center border border-indigo-100 group-hover:scale-105 transition-transform">
            <FileCode class="w-6 h-6" />
          </div>
          <span class="text-[11px] font-semibold px-2.5 py-0.5 bg-indigo-50 text-indigo-700 border border-indigo-200">
            OpenAPI 3.0.4
          </span>
        </div>
        <div>
          <h2 class="text-lg font-bold text-slate-900 group-hover:text-indigo-600 transition-colors">
            Specyfikacja OAS (API)
          </h2>
          <p class="text-xs text-slate-600 mt-2 leading-relaxed">
            Pełny kontrakt REST API: endpointy sesyjne, operacje portfela, klasy szkolne,
            ewidencja wpłat za dzieci, zbiórki i uprawnienia administratora.
          </p>
        </div>
      </div>
      <div class="mt-6 pt-4 border-t border-slate-100 flex items-center justify-between text-xs font-semibold text-indigo-600 group-hover:translate-x-1 transition-transform">
        <span>Przejdź do specyfikacji OAS</span>
        <ArrowRight class="w-4 h-4" />
      </div>
    </div>

    <!-- Tile 2: Doxygen Code Documentation -->
    <div
      role="button"
      tabindex="0"
      onclick={() => router.navigate('/documentation/API')}
      onkeydown={(e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); router.navigate('/documentation/API'); } }}
      class="group bg-white border border-slate-200 hover:border-purple-500 hover:shadow-md transition-all p-6 flex flex-col justify-between cursor-pointer relative"
    >
      <div class="space-y-4">
        <div class="flex items-center justify-between">
          <div class="w-12 h-12 bg-purple-50 text-purple-600 flex items-center justify-center border border-purple-100 group-hover:scale-105 transition-transform">
            <BookOpen class="w-6 h-6" />
          </div>
          <span class="text-[11px] font-semibold px-2.5 py-0.5 bg-purple-50 text-purple-700 border border-purple-200">
            Doxygen / C23
          </span>
        </div>
        <div>
          <h2 class="text-lg font-bold text-slate-900 group-hover:text-purple-600 transition-colors">
            Dokumentacja kodu (Doxygen)
          </h2>
          <p class="text-xs text-slate-600 mt-2 leading-relaxed">
            Generowana dokumentacja struktur C23, asynchronicznego serwera io_uring,
            buforów OpenSSL TLS 1.3, mechanizmu skalowania workerów i API bazy danych.
          </p>
        </div>
      </div>
      <div class="mt-6 pt-4 border-t border-slate-100 flex items-center justify-between text-xs font-semibold text-purple-600 group-hover:translate-x-1 transition-transform">
        <span>Przejdź do dokumentacji kodu</span>
        <ArrowRight class="w-4 h-4" />
      </div>
    </div>

    <!-- Tile 3: DB Designer Schema -->
    <div
      role="button"
      tabindex="0"
      onclick={() => router.navigate('/documentation/database')}
      onkeydown={(e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); router.navigate('/documentation/database'); } }}
      class="group bg-white border border-slate-200 hover:border-emerald-500 hover:shadow-md transition-all p-6 flex flex-col justify-between cursor-pointer relative"
    >
      <div class="space-y-4">
        <div class="flex items-center justify-between">
          <div class="w-12 h-12 bg-emerald-50 text-emerald-600 flex items-center justify-center border border-emerald-100 group-hover:scale-105 transition-transform">
            <Database class="w-6 h-6" />
          </div>
          <span class="text-[11px] font-semibold px-2.5 py-0.5 bg-emerald-50 text-emerald-700 border border-emerald-200">
            PostgreSQL / DB Designer
          </span>
        </div>
        <div>
          <h2 class="text-lg font-bold text-slate-900 group-hover:text-emerald-600 transition-colors">
            Schemat bazy (DB Designer)
          </h2>
          <p class="text-xs text-slate-600 mt-2 leading-relaxed">
            Relacyjny model danych w standardzie DB Designer: 13 tabel PostgreSQL,
            klucze obce, więzy spójności CHECK, unikalne subkonta oraz indeksy bazy.
          </p>
        </div>
      </div>
      <div class="mt-6 pt-4 border-t border-slate-100 flex items-center justify-between text-xs font-semibold text-emerald-600 group-hover:translate-x-1 transition-transform">
        <span>Przejdź do schematu bazy</span>
        <ArrowRight class="w-4 h-4" />
      </div>
    </div>
  </section>

  <!-- Technical Documentation Markdown Section -->
  <section class="bg-white border border-slate-200 p-6 sm:p-8 space-y-6">
    <div class="flex flex-col sm:flex-row sm:items-center justify-between gap-4 border-b border-slate-200 pb-4">
      <div class="flex items-center gap-2.5">
        <FileText class="w-5 h-5 text-indigo-600" />
        <h2 class="text-xl font-bold text-slate-900">Opis techniczny projektu (DOCUMENTATION.md)</h2>
      </div>
      <div class="flex items-center gap-2">
        <span class="text-xs text-slate-500">Format: GitHub Flavored Markdown</span>
      </div>
    </div>

    {#if loadingDoc}
      <div class="py-12 text-center text-slate-500 text-sm flex items-center justify-center gap-2">
        <RefreshCw class="w-4 h-4 animate-spin text-indigo-600" />
        <span>Ładowanie dokumentacji...</span>
      </div>
    {:else if errorDoc}
      <div class="p-4 bg-amber-50 border border-amber-200 text-amber-800 text-sm">
        {errorDoc}
      </div>
    {:else}
      <div class="markdown-body prose max-w-none text-slate-800 leading-relaxed text-sm">
        <!-- Render parsed Markdown HTML -->
        {@html renderedHtml}
      </div>
    {/if}
  </section>
</div>

<style>
  :global(.markdown-body h1) {
    font-size: 1.75rem;
    font-weight: 800;
    margin-top: 1.5rem;
    margin-bottom: 1rem;
    color: #0f172a;
    border-bottom: 2px solid #e2e8f0;
    padding-bottom: 0.5rem;
  }
  :global(.markdown-body h2) {
    font-size: 1.35rem;
    font-weight: 700;
    margin-top: 1.75rem;
    margin-bottom: 0.75rem;
    color: #1e293b;
    border-bottom: 1px solid #f1f5f9;
    padding-bottom: 0.35rem;
  }
  :global(.markdown-body h3) {
    font-size: 1.15rem;
    font-weight: 600;
    margin-top: 1.25rem;
    margin-bottom: 0.5rem;
    color: #334155;
  }
  :global(.markdown-body p) {
    margin-bottom: 0.85rem;
    line-height: 1.65;
  }
  :global(.markdown-body ul, .markdown-body ol) {
    margin-bottom: 1rem;
    padding-left: 1.5rem;
  }
  :global(.markdown-body ul) {
    list-style-type: disc;
  }
  :global(.markdown-body ol) {
    list-style-type: decimal;
  }
  :global(.markdown-body li) {
    margin-bottom: 0.35rem;
  }
  :global(.markdown-body pre) {
    background-color: #0f172a;
    color: #f8fafc;
    padding: 1rem;
    overflow-x: auto;
    font-family: monospace;
    font-size: 0.85rem;
    margin-bottom: 1.25rem;
  }
  :global(.markdown-body code) {
    background-color: #f1f5f9;
    color: #0f172a;
    padding: 0.15rem 0.35rem;
    font-size: 0.85rem;
    font-family: monospace;
  }
  :global(.markdown-body pre code) {
    background-color: transparent;
    color: inherit;
    padding: 0;
  }
  :global(.markdown-body table) {
    width: 100%;
    border-collapse: collapse;
    margin-bottom: 1.5rem;
    font-size: 0.85rem;
  }
  :global(.markdown-body th, .markdown-body td) {
    border: 1px solid #cbd5e1;
    padding: 0.5rem 0.75rem;
    text-align: left;
  }
  :global(.markdown-body th) {
    background-color: #f8fafc;
    font-weight: 600;
  }
  :global(.markdown-body blockquote) {
    border-left: 4px solid #6366f1;
    padding-left: 1rem;
    color: #475569;
    margin-bottom: 1rem;
    background-color: #f8fafc;
    padding: 0.75rem 1rem;
  }
</style>
