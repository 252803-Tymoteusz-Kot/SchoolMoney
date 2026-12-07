<script lang="ts">
  import { onMount } from 'svelte';
  import { auth } from '../lib/state/auth.svelte';
  import { router } from '../lib/router.svelte';
  import Navbar from './layout/Navbar.svelte';
  import TopupModal from './layout/TopupModal.svelte';
  import NoClassNotice from './layout/NoClassNotice.svelte';
  import ConfirmDialog from './layout/ConfirmDialog.svelte';
  import { membership } from '../lib/state/membership.svelte';
  import { sync } from '../lib/state/sync.svelte';

  /* Views */
  import AuthView from './auth/AuthView.svelte';
  import DashboardView from './dashboard/DashboardView.svelte';
  import ChildrenView from './children/ChildrenView.svelte';
  import ClassesView from './classes/ClassesView.svelte';
  import CollectionsView from './collections/CollectionsView.svelte';
  import WalletView from './wallet/WalletView.svelte';
  import ReportsView from './reports/ReportsView.svelte';
  import ChatView from './chat/ChatView.svelte';
  import AdminView from './admin/AdminView.svelte';
  import DocumentationView from './documentation/DocumentationView.svelte';
  import DocumentationOasView from './documentation/DocumentationOasView.svelte';
  import DocumentationApiView from './documentation/DocumentationApiView.svelte';
  import DocumentationDatabaseView from './documentation/DocumentationDatabaseView.svelte';

  let isTopupOpen = $state<boolean>(false);
  // Spinner only while restoring the session; login errors must stay on the AuthView.
  let booting = $state<boolean>(true);

  // Load class membership whenever a different user logs in (administrators have no classes).
  let membershipFor: string | null = null;
  $effect(() => {
    const uid = auth.user?.id ?? null;
    if (uid && uid !== membershipFor) {
      membershipFor = uid;
      if (auth.isAdmin) membership.reset();
      else membership.refresh();
    } else if (!uid) {
      membershipFor = null;
      membership.reset();
    }
  });

  // Parents without an (approved) class get the dashboard join panel, children, wallet and the
  // Classes tab (where they can create their own class); class-only tabs show a notice.
  const needsClass = $derived(!auth.isAdmin && membership.loaded && !membership.hasClass);

  // Technical documentation is reachable only from the login screen (signed-out users).
  // A signed-in user who opens a /documentation link is sent back to the application.
  const showDocumentation = $derived(!auth.isAuthenticated && router.matchRoute('/documentation'));
  $effect(() => {
    if (!booting && auth.isAuthenticated && router.matchRoute('/documentation')) {
      router.navigate(auth.isAdmin ? '/admin' : '/');
    }
  });

  // The administrator only has the accounts panel and private messages.
  $effect(() => {
    if (!booting && auth.isAdmin && !router.matchRoute('/admin') && !router.matchRoute('/chat')) {
      router.navigate('/admin');
    }
  });

  $effect(() => {
    const p = router.currentPath;
    if (auth.isAuthenticated && p.startsWith('/documentation')) return;
    if (p.startsWith('/documentation/database')) document.title = 'Schemat bazy danych | SchoolMoney';
    else if (p.startsWith('/documentation/specification')) document.title = 'Specyfikacja OAS | SchoolMoney';
    else if (p.startsWith('/documentation/API') || p.startsWith('/documentation/api')) document.title = 'Dokumentacja Doxygen | SchoolMoney';
    else if (p.startsWith('/documentation')) document.title = 'Dokumentacja techniczna | SchoolMoney';
    else if (!auth.isAuthenticated) {
      document.title = 'Logowanie | SchoolMoney';
    } else {
      if (p.startsWith('/children')) document.title = 'Dane dzieci | SchoolMoney';
      else if (p.startsWith('/classes')) document.title = 'Klasy | SchoolMoney';
      else if (p.startsWith('/collections')) document.title = 'Zbiórki | SchoolMoney';
      else if (p.startsWith('/wallet')) document.title = 'Rachunki | SchoolMoney';
      else if (p.startsWith('/reports')) document.title = 'Raporty | SchoolMoney';
      else if (p.startsWith('/chat')) document.title = 'Komunikator | SchoolMoney';
      else if (p.startsWith('/admin')) document.title = 'Panel Administratora | SchoolMoney';
      else document.title = auth.isAdmin ? 'Panel administratora | SchoolMoney' : 'Moje dzieci | SchoolMoney';
    }
  });

  onMount(() => {
    const cleanupRouter = router.init();
    const stopSync = sync.start(); // live refresh of server-side changes (see lib/state/sync)
    auth.init().finally(() => (booting = false));
    return () => {
      cleanupRouter();
      stopSync();
    };
  });
</script>

{#if booting}
  <div class="min-h-screen flex items-center justify-center gap-2.5 p-8 text-slate-500">
    <span class="flag-mark"></span>
    <p>Ładowanie…</p>
  </div>
{:else if showDocumentation}
  <div class="min-h-screen text-slate-900 font-sans flex flex-col justify-between selection:bg-indigo-200">
    <div>
      <header class="sticky top-0 z-40 bg-white border-b border-slate-200 print:hidden">
        <div class="max-w-6xl mx-auto px-4 sm:px-6 lg:px-8 h-16 flex items-center justify-between">
          <button
            type="button"
            class="flex items-center gap-2.5 shrink-0"
            onclick={() => router.navigate('/')}
          >
            <span class="flag-mark"></span>
            <span class="font-bold text-xl">SchoolMoney</span>
          </button>
          <div class="flex items-center gap-3">
            <button
              type="button"
              onclick={() => router.navigate('/documentation')}
              class="px-3 py-1.5 text-sm font-semibold whitespace-nowrap {router.currentPath === '/documentation' ? 'text-indigo-600' : 'text-slate-600 hover:text-slate-900'}"
            >
              Dokumentacja
            </button>
            <button
              type="button"
              onclick={() => router.navigate('/')}
              class="px-3.5 py-2 bg-indigo-600 hover:bg-indigo-700 text-white text-xs font-semibold whitespace-nowrap"
            >
              Wróć do logowania
            </button>
          </div>
        </div>
      </header>

      <main class="max-w-6xl mx-auto px-4 sm:px-6 lg:px-8 py-8 sm:py-10">
        {#if router.matchRoute('/documentation/database')}
          <DocumentationDatabaseView />
        {:else if router.matchRoute('/documentation/API') || router.matchRoute('/documentation/api')}
          <DocumentationApiView />
        {:else if router.matchRoute('/documentation/specification')}
          <DocumentationOasView />
        {:else}
          <DocumentationView />
        {/if}
      </main>
    </div>

    <footer class="bg-white border-t border-slate-200 mt-12 py-5 print:hidden">
      <div class="max-w-6xl mx-auto px-4 sm:px-6 lg:px-8 flex flex-col sm:flex-row justify-between gap-2 text-sm text-slate-500">
        <span><span class="font-semibold text-slate-800">SchoolMoney</span>, zbiórki klasowe i ich rozliczenia</span>
        <span>Projektowanie Aplikacji Webowych, 2026/27</span>
      </div>
    </footer>
  </div>
{:else if !auth.isAuthenticated}
  <AuthView />
{:else}
  <div class="min-h-screen text-slate-900 font-sans flex flex-col justify-between selection:bg-indigo-200">
    <div>
      <Navbar onOpenTopup={auth.isAdmin ? undefined : () => (isTopupOpen = true)} />

      <main class="max-w-6xl mx-auto px-4 sm:px-6 lg:px-8 py-8 sm:py-10">
        {#if auth.isAdmin}
          {#if router.matchRoute('/chat')}
            <ChatView />
          {:else}
            <AdminView />
          {/if}
        {:else if needsClass && (router.matchRoute('/collections') || router.matchRoute('/reports') || router.matchRoute('/chat'))}
          <NoClassNotice />
        {:else if router.matchRoute('/children')}
          <ChildrenView />
        {:else if router.matchRoute('/classes')}
          <ClassesView />
        {:else if router.matchRoute('/collections')}
          <CollectionsView />
        {:else if router.matchRoute('/wallet')}
          <WalletView onOpenTopup={() => (isTopupOpen = true)} />
        {:else if router.matchRoute('/reports')}
          <ReportsView />
        {:else if router.matchRoute('/chat')}
          <ChatView />
        {:else if router.matchRoute('/admin')}
          <div class="max-w-md mx-auto mt-16 p-6 bg-white border border-rose-200 text-center">
            <h2 class="text-lg font-bold text-rose-600 mb-2">Brak uprawnień</h2>
            <p class="text-sm text-slate-500">Dostęp do tej sekcji wymaga uprawnień administratora.</p>
          </div>
        {:else}
          <DashboardView onOpenTopup={() => (isTopupOpen = true)} />
        {/if}
      </main>
    </div>

    <footer class="bg-white border-t border-slate-200 mt-12 py-5 print:hidden">
      <div class="max-w-6xl mx-auto px-4 sm:px-6 lg:px-8 flex flex-col sm:flex-row justify-between gap-2 text-sm text-slate-500">
        <span><span class="font-semibold text-slate-800">SchoolMoney</span>, zbiórki klasowe i ich rozliczenia</span>
        <span>Projektowanie Aplikacji Webowych, 2026/27</span>
      </div>
    </footer>

    {#if !auth.isAdmin}
      <TopupModal isOpen={isTopupOpen} onClose={() => (isTopupOpen = false)} />
    {/if}
  </div>
{/if}

<ConfirmDialog />
