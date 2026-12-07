<script lang="ts">
  import { router } from '../../lib/router.svelte';
  import {
    ArrowLeft,
    BookOpen,
    ExternalLink,
    Maximize2,
    Minimize2,
    RefreshCw,
    Server,
    Database,
    Code
  } from 'lucide-svelte';

  let isFullscreen = $state<boolean>(false);
  let iframeKey = $state<number>(0);

  function reloadIframe() {
    iframeKey++;
  }

  function toggleFullscreen() {
    isFullscreen = !isFullscreen;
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
        <span class="text-slate-900 font-semibold">Doxygen API</span>
      </div>
      <h1 class="text-2xl sm:text-3xl font-bold text-slate-900 flex items-center gap-2.5">
        <BookOpen class="w-7 h-7 text-purple-600" />
        Dokumentacja kodu C23 (Doxygen)
      </h1>
      <p class="text-xs text-slate-600">
        Przeglądaj wygenerowaną dokumentację klas, struktur, procedur wielowątkowych i API bazy danych.
      </p>
    </div>

    <div class="flex items-center gap-2">
      <button
        onclick={reloadIframe}
        title="Przeładuj okno Doxygen"
        class="px-3 py-1.5 bg-white border border-slate-300 hover:border-slate-400 text-slate-700 text-xs font-semibold flex items-center gap-1.5 transition-colors"
      >
        <RefreshCw class="w-4 h-4 text-slate-500" />
        <span>Odśwież</span>
      </button>

      <button
        onclick={toggleFullscreen}
        title={isFullscreen ? 'Zmniejsz okno' : 'Rozwiń na pełny ekran'}
        class="px-3 py-1.5 bg-white border border-slate-300 hover:border-slate-400 text-slate-700 text-xs font-semibold flex items-center gap-1.5 transition-colors"
      >
        {#if isFullscreen}
          <Minimize2 class="w-4 h-4 text-purple-600" />
          <span>Zamknij pełny ekran</span>
        {:else}
          <Maximize2 class="w-4 h-4 text-slate-500" />
          <span>Pełny ekran</span>
        {/if}
      </button>

      <a
        href="/doxygen/index.html"
        target="_blank"
        rel="noopener noreferrer"
        class="px-3 py-1.5 bg-purple-600 hover:bg-purple-700 text-white text-xs font-semibold flex items-center gap-1.5 transition-colors"
      >
        <ExternalLink class="w-4 h-4" />
        <span>Otwórz w nowej karcie</span>
      </a>
    </div>
  </div>

  <!-- C23 Architecture Highlights Cards -->
  <div class="grid grid-cols-1 md:grid-cols-3 gap-4">
    <div class="bg-white border border-slate-200 p-4 space-y-2">
      <div class="flex items-center gap-2 text-purple-600 font-bold text-xs">
        <Server class="w-4 h-4" />
        <span>https_server.c / .h</span>
      </div>
      <p class="text-xs text-slate-600 leading-relaxed">
        Asynchroniczny serwer HTTPS oparty o Linux <strong>io_uring</strong>, z buforami pamięciowymi <strong>OpenSSL BIO</strong>,
        obsługą multishot accept oraz automatycznym skalowaniem workerów pod obciążeniem.
      </p>
    </div>

    <div class="bg-white border border-slate-200 p-4 space-y-2">
      <div class="flex items-center gap-2 text-indigo-600 font-bold text-xs">
        <Code class="w-4 h-4" />
        <span>schoolmoney_srv.c</span>
      </div>
      <p class="text-xs text-slate-600 leading-relaxed">
        Główny dyspozytor aplikacji: routing endpointów REST, bezpieczna obsługa ciasteczek sesyjnych,
        autoryzacja ról (RBAC) oraz serializacja i deserializacja struktur <strong>cJSON</strong>.
      </p>
    </div>

    <div class="bg-white border border-slate-200 p-4 space-y-2">
      <div class="flex items-center gap-2 text-emerald-600 font-bold text-xs">
        <Database class="w-4 h-4" />
        <span>db_api.c / .h</span>
      </div>
      <p class="text-xs text-slate-600 leading-relaxed">
        Warstwa dostępu do bazy danych PostgreSQL (<strong>libpq</strong>), pełna transakcyjność ACID,
        szyfrowanie haseł funkcją <strong>crypt() / bcrypt</strong> oraz spójność operacji finansowych.
      </p>
    </div>
  </div>

  <!-- Interactive Embedded Doxygen Viewer -->
  <div
    class="bg-white border border-slate-300 shadow-sm transition-all {isFullscreen
      ? 'fixed inset-0 z-50 p-4 bg-slate-900/80 flex flex-col'
      : 'w-full'}"
  >
    {#if isFullscreen}
      <div class="flex items-center justify-between bg-white px-4 py-2 border border-b-0 border-slate-300">
        <span class="font-bold text-xs text-slate-800">Podgląd dokumentacji Doxygen (pełny ekran)</span>
        <button
          onclick={toggleFullscreen}
          class="px-2 py-1 text-xs bg-slate-100 hover:bg-slate-200 text-slate-700 font-semibold"
        >
          Zamknij [ESC]
        </button>
      </div>
    {/if}

    {#key iframeKey}
      <iframe
        src="/doxygen/index.html"
        title="Doxygen API Documentation"
        class="w-full bg-white border-0 {isFullscreen ? 'flex-1' : 'h-[750px]'}"
      ></iframe>
    {/key}
  </div>
</div>
