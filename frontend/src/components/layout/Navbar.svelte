<script lang="ts">
  import { zl } from '../../lib/money';
  import { auth } from '../../lib/state/auth.svelte';
  import { router } from '../../lib/router.svelte';
  import ProfileModal from './ProfileModal.svelte';
  import { LogOut } from 'lucide-svelte';

  let { onOpenTopup }: { onOpenTopup?: () => void } = $props();

  let isProfileOpen = $state<boolean>(false);

  // Few, plainly named sections. "Moje dzieci" is the start page for parents
  // (student ID cards + payments), so there is no separate "Dzieci" tab.
  // The administrator only manages accounts (no collections, reports, classes or wallet).
  // The technical documentation is linked only from the login screen.
  const navItems = $derived(
    auth.isAdmin
      ? [
          { path: '/admin', label: 'Użytkownicy' },
          { path: '/chat', label: 'Wiadomości' },
        ]
      : [
          { path: '/', label: 'Moje dzieci' },
          { path: '/collections', label: 'Zbiórki' },
          { path: '/classes', label: 'Klasy' },
          { path: '/wallet', label: 'Portfel' },
          { path: '/chat', label: 'Czat' },
          { path: '/reports', label: 'Raporty' },
        ]
  );

  const roleLabel = $derived(auth.isAdmin ? 'administrator' : auth.isTreasurer ? 'rodzic i skarbnik' : 'rodzic');

  function isActive(path: string): boolean {
    if (path === '/admin' && router.currentPath === '/') return true;
    if (path === '/' && router.matchRoute('/children')) return true;
    return path === '/' ? router.currentPath === '/' : router.matchRoute(path);
  }

  async function handleLogout() {
    await auth.logout();
    router.navigate('/');
  }
</script>

<header class="sticky top-0 z-40 bg-white border-b border-slate-200 print:hidden">
  <div class="max-w-6xl mx-auto px-4 sm:px-6 lg:px-8 h-16 flex items-center gap-4 xl:gap-6">
    <button
      type="button"
      class="flex items-center gap-2.5 shrink-0"
      onclick={() => router.navigate(auth.isAdmin ? '/admin' : '/')}
    >
      <span class="flag-mark"></span>
      <span class="font-bold text-xl {auth.isAdmin ? '' : 'hidden sm:inline'}">SchoolMoney</span>
    </button>

    <!-- Sections (desktop) -->
    <nav class="hidden lg:flex items-center gap-0.5 xl:gap-1 h-full min-w-0" aria-label="Główne menu">
      {#each navItems as item (item.path)}
        {@const active = isActive(item.path)}
        <button
          type="button"
          onclick={() => router.navigate(item.path)}
          aria-current={active ? 'page' : undefined}
          class="h-full px-3 text-[15px] whitespace-nowrap border-b-[3px] transition-colors {active
            ? 'border-slate-900 text-slate-900 font-semibold'
            : 'border-transparent text-slate-500 hover:text-slate-900'}"
        >
          {item.label}
        </button>
      {/each}
    </nav>

    <div class="ml-auto flex items-center gap-3 sm:gap-4 shrink-0">
      {#if !auth.isAdmin}
        <button
          type="button"
          onclick={() => router.navigate('/wallet')}
          class="text-right leading-tight"
          title="Przejdź do portfela"
        >
          <span class="hidden sm:block text-xs text-slate-500">Saldo</span>
          <span class="font-bold tabular-nums whitespace-nowrap">{zl(auth.balance)}</span>
        </button>
        {#if onOpenTopup}
          <button
            type="button"
            onclick={onOpenTopup}
            class="bg-slate-900 hover:bg-slate-700 text-white text-sm font-semibold px-3.5 py-2 transition-colors whitespace-nowrap"
          >
            Doładuj
          </button>
        {/if}
      {/if}

      <button
        type="button"
        onclick={() => (isProfileOpen = true)}
        title="Twój profil"
        class="flex items-center gap-2 pl-3 sm:pl-4 border-l border-slate-200"
      >
        <img
          src={auth.user?.avatar_url || `https://api.dicebear.com/7.x/avataaars/svg?seed=${auth.user?.name}`}
          alt=""
          class="w-8 h-8 rounded-full bg-slate-100 border border-slate-200"
        />
        <span class="hidden xl:block text-left leading-tight max-w-[11rem]">
          <span class="block text-sm font-semibold truncate">{auth.user?.name} {auth.user?.surname}</span>
          <span class="block text-xs text-slate-500 truncate">{roleLabel}</span>
        </span>
      </button>

      <button
        type="button"
        onclick={handleLogout}
        title="Wyloguj się"
        aria-label="Wyloguj się"
        class="p-2 text-slate-500 hover:text-rose-600 transition-colors"
      >
        <LogOut class="w-5 h-5" />
      </button>
    </div>
  </div>

  <!-- Sections (mobile / tablet) -->
  <nav class="lg:hidden border-t border-slate-200 overflow-x-auto no-scrollbar" aria-label="Główne menu">
    <div class="flex gap-1 px-2 sm:px-4">
      {#each navItems as item (item.path)}
        {@const active = isActive(item.path)}
        <button
          type="button"
          onclick={() => router.navigate(item.path)}
          aria-current={active ? 'page' : undefined}
          class="shrink-0 px-3 py-2.5 text-sm whitespace-nowrap border-b-[3px] {active
            ? 'border-slate-900 font-semibold'
            : 'border-transparent text-slate-500'}"
        >
          {item.label}
        </button>
      {/each}
    </div>
  </nav>
</header>

<ProfileModal isOpen={isProfileOpen} onClose={() => (isProfileOpen = false)} />
