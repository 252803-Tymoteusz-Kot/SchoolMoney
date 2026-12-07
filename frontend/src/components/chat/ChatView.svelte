<script lang="ts">
  import { onMount, onDestroy } from 'svelte';
  import { auth } from '../../lib/state/auth.svelte';
  import { api } from '../../lib/api/schoolmoney';
  import { router } from '../../lib/router.svelte';
  import { onSync } from '../../lib/state/sync.svelte';
  import type { ChatMessage, ChatThread, ChatContact, SchoolClass } from '../../lib/types';
  import {
    MessageSquare,
    User as UserIcon,
    Send,
    RefreshCw,
    GraduationCap,
    Clock,
    Search,
    X
  } from 'lucide-svelte';

  let activeTab = $state<'classes' | 'direct'>(auth.isAdmin ? 'direct' : 'classes');
  let contacts = $state<ChatContact[]>([]);
  // Search box of the private-messages sidebar: filters existing threads and finds new people
  // (class parents are matched also by their children's names, shown in `relation`).
  let contactSearch = $state<string>('');
  let classes = $state<SchoolClass[]>([]);
  let selectedClassId = $state<string | null>(null);

  let directThreads = $state<ChatThread[]>([]);
  let selectedDirectUserId = $state<string | null>(null);
  let selectedDirectUserName = $state<string>('');

  const searchQuery = $derived(contactSearch.trim().toLowerCase());

  function matches(name: string, email: string, extra = ''): boolean {
    const q = searchQuery;
    return !q || name.toLowerCase().includes(q) || email.toLowerCase().includes(q) || extra.toLowerCase().includes(q);
  }

  const visibleThreads = $derived(
    directThreads.filter((t) => {
      const c = contacts.find((x) => x.user_id === t.user_id);
      return matches(t.user_name, t.email ?? '', c?.relation ?? '');
    })
  );

  // People found by the search that I have no conversation with yet.
  const searchResults = $derived(
    searchQuery
      ? contacts
          .filter((c) => !directThreads.some((t) => t.user_id === c.user_id))
          .filter((c) => matches(c.user_name, c.email, c.relation))
          .slice(0, 12)
      : []
  );

  function relationOf(userId: string): string {
    return contacts.find((c) => c.user_id === userId)?.relation ?? '';
  }

  let messages = $state<ChatMessage[]>([]);
  let newMessage = $state<string>('');
  let loading = $state<boolean>(false);
  let sending = $state<boolean>(false);
  let error = $state<string | null>(null);
  let pollInterval: ReturnType<typeof setInterval> | null = null;
  let messagesContainer = $state<HTMLDivElement | null>(null);

  async function loadInitialData(silent = false) {
    if (!silent) {
      loading = true;
      error = null;
    }
    try {
      if (!auth.isAdmin) {
        const cls = await api.classes.list();
        classes = cls;
        // "Otwórz czat klasy" links to /chat?class_id=...
        const wanted = router.param('class_id');
        if (!silent && wanted && cls.some((c) => c.id === wanted)) {
          selectedClassId = wanted;
          activeTab = 'classes';
        } else if (cls.length > 0 && (!selectedClassId || !cls.some((c) => c.id === selectedClassId))) {
          selectedClassId = cls[0].id;
        }
      }

      const [threads, cts] = await Promise.all([
        api.chat.getDirectThreads(),
        api.chat.getContacts().catch(() => [] as ChatContact[]),
      ]);
      directThreads = threads;
      contacts = cts;

      // "Napisz wiadomość" links (e.g. from the admin panel) open /chat?user_id=...
      const wantedUser = silent ? null : router.param('user_id');
      if (wantedUser) {
        const t = threads.find((x) => x.user_id === wantedUser);
        const c = cts.find((x) => x.user_id === wantedUser);
        if (t || c) {
          activeTab = 'direct';
          selectedDirectUserId = wantedUser;
          selectedDirectUserName = (t ?? c)!.user_name;
        }
      }

      await fetchCurrentMessages();
    } catch (e: unknown) {
      if (!silent) error = (e as Error).message || 'Błąd ładowania danych czatu';
    } finally {
      loading = false;
    }
  }

  async function fetchCurrentMessages() {
    try {
      if (activeTab === 'classes' && selectedClassId) {
        messages = await api.chat.getClassMessages(selectedClassId);
      } else if (activeTab === 'direct' && selectedDirectUserId) {
        messages = await api.chat.getDirectMessages(selectedDirectUserId);
      } else {
        messages = [];
      }
      scrollToBottom();
    } catch (e: unknown) {
      console.error('Fetch messages error:', e);
    }
  }

  function scrollToBottom() {
    setTimeout(() => {
      if (messagesContainer) {
        messagesContainer.scrollTop = messagesContainer.scrollHeight;
      }
    }, 50);
  }

  async function handleSendMessage(e?: Event) {
    if (e) e.preventDefault();
    const text = newMessage.trim();
    if (!text || sending) return;

    sending = true;
    error = null;
    try {
      if (activeTab === 'classes' && selectedClassId) {
        await api.chat.sendClassMessage(selectedClassId, text);
      } else if (activeTab === 'direct' && selectedDirectUserId) {
        await api.chat.sendDirectMessage(selectedDirectUserId, text);
        directThreads = await api.chat.getDirectThreads();
      }
      newMessage = '';
      await fetchCurrentMessages();
    } catch (e: unknown) {
      error = (e as Error).message || 'Nie udało się wysłać wiadomości';
    } finally {
      sending = false;
    }
  }

  function selectClass(id: string) {
    selectedClassId = id;
    fetchCurrentMessages();
  }

  function startConversation(c: ChatContact) {
    activeTab = 'direct';
    selectDirectUser({ user_id: c.user_id, user_name: c.user_name, email: c.email, avatar_url: c.avatar_url });
    contactSearch = '';
  }

  function selectDirectUser(thread: ChatThread) {
    selectedDirectUserId = thread.user_id;
    selectedDirectUserName = thread.user_name;
    fetchCurrentMessages();
  }

  function formatTime(iso: string) {
    if (!iso) return '';
    try {
      const d = new Date(iso);
      return d.toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' }) + ', ' + d.toLocaleDateString([], { day: 'numeric', month: 'short' });
    } catch {
      return iso;
    }
  }

  // Live updates: new threads, new class members, classes joined in the meantime.
  onSync(() => loadInitialData(true));

  onMount(() => {
    loadInitialData();
    pollInterval = setInterval(fetchCurrentMessages, 5000);
  });

  onDestroy(() => {
    if (pollInterval) clearInterval(pollInterval);
  });
</script>

<div>
  <div class="mb-6 flex flex-col sm:flex-row sm:items-center sm:justify-between gap-4">
    <div>
      <h1 class="text-3xl font-bold text-slate-900">Komunikator
      </h1>
      <p class="text-sm text-slate-500 mt-1">
        Czat klasy i wiadomości prywatne
      </p>
    </div>

    <!-- Tab switcher -->
    <div class="flex items-center gap-1 bg-white border border-slate-200 p-1">
      {#if !auth.isAdmin}
      <button
        onclick={() => { activeTab = 'classes'; fetchCurrentMessages(); }}
        class="px-4 py-2 text-sm font-semibold transition-colors flex items-center gap-2 {activeTab === 'classes' ? 'bg-emerald-500 text-white' : 'text-slate-500 hover:text-slate-900'}"
      >
        <GraduationCap class="w-4 h-4" />
        Czat klasowy
      </button>
      {/if}
      <button
        onclick={() => { activeTab = 'direct'; fetchCurrentMessages(); }}
        class="px-4 py-2 text-sm font-semibold transition-colors flex items-center gap-2 {activeTab === 'direct' ? 'bg-emerald-500 text-white' : 'text-slate-500 hover:text-slate-900'}"
      >
        <UserIcon class="w-4 h-4" />
        Wiadomości prywatne
      </button>
    </div>
  </div>

  <div class="grid grid-cols-1 md:grid-cols-12 gap-6 bg-white border border-slate-200 overflow-hidden min-h-[600px] max-h-[750px]">
    <!-- Left Sidebar: Channels / Threads -->
    <div class="md:col-span-4 lg:col-span-3 border-r border-slate-200 flex flex-col bg-slate-100/70">
      <div class="p-4 border-b border-slate-200 flex items-center justify-between">
        <h2 class="text-xs font-bold text-slate-500">
          {activeTab === 'classes' ? 'Twoje klasy' : 'Wątki rozmów'}
        </h2>
        <button
          onclick={() => loadInitialData()}
          title="Odśwież"
          class="p-1 text-slate-500 hover:text-slate-900 hover:bg-slate-100 transition-colors"
        >
          <RefreshCw class="w-4 h-4 {loading ? 'animate-spin text-emerald-600' : ''}" />
        </button>
      </div>

      <div class="flex-1 overflow-y-auto p-2 space-y-1">
        {#if activeTab === 'classes'}
          {#if classes.length === 0}
            <div class="p-4 text-center text-xs text-slate-500">
              Nie należysz do żadnej klasy.
            </div>
          {:else}
            {#each classes as c}
              <button
                onclick={() => selectClass(c.id)}
                class="w-full text-left p-3 transition-colors flex items-center gap-3 {selectedClassId === c.id ? 'bg-emerald-100 text-slate-900 border border-emerald-200' : 'text-slate-600 hover:bg-slate-100'}"
              >
                <div class="w-9 h-9 bg-emerald-50 text-emerald-600 flex items-center justify-center font-bold text-sm shrink-0">
                  <GraduationCap class="w-5 h-5" />
                </div>
                <div class="truncate flex-1">
                  <div class="font-semibold text-sm truncate">{c.name}</div>
                  <div class="text-xs text-slate-500 truncate">{c.school_name || 'Szkoła'}</div>
                </div>
              </button>
            {/each}
          {/if}
        {:else}
          <div class="relative mb-2">
            <Search class="w-4 h-4 absolute left-2.5 top-1/2 -translate-y-1/2 text-slate-500" />
            <input
              type="search"
              bind:value={contactSearch}
              placeholder={auth.isAdmin ? 'Szukaj użytkownika…' : 'Szukaj rodzica, dziecka, skarbnika…'}
              aria-label="Wyszukaj osobę"
              class="w-full pl-8 pr-8 py-2 bg-white border border-slate-300 text-xs text-slate-900 focus:outline-none focus:border-indigo-500"
            />
            {#if contactSearch}
              <button
                type="button"
                onclick={() => (contactSearch = '')}
                aria-label="Wyczyść wyszukiwanie"
                class="absolute right-2 top-1/2 -translate-y-1/2 text-slate-400 hover:text-slate-700"
              >
                <X class="w-3.5 h-3.5" />
              </button>
            {/if}
          </div>

          {#if searchResults.length > 0}
            <div class="px-1 pt-1 pb-1 text-[10px] font-bold text-slate-500">Nowa rozmowa</div>
            {#each searchResults as c (c.user_id)}
              <button
                onclick={() => startConversation(c)}
                class="w-full text-left p-2.5 transition-colors flex items-center gap-3 text-slate-600 hover:bg-white border border-transparent hover:border-slate-200"
              >
                <div class="w-8 h-8 rounded-full bg-indigo-50 text-indigo-700 flex items-center justify-center font-bold text-[11px] shrink-0 border border-indigo-200">
                  {c.user_name.slice(0, 2).toUpperCase()}
                </div>
                <div class="min-w-0 flex-1">
                  <div class="font-semibold text-sm truncate text-slate-900">{c.user_name}</div>
                  <div class="text-[11px] text-slate-500 truncate">{c.relation}</div>
                </div>
              </button>
            {/each}
            {#if visibleThreads.length > 0}
              <div class="px-1 pt-2 pb-1 text-[10px] font-bold text-slate-500">Twoje rozmowy</div>
            {/if}
          {:else if searchQuery && visibleThreads.length === 0}
            <div class="p-4 text-center text-xs text-slate-500">Nie znaleziono osoby „{contactSearch}”.</div>
          {/if}

          {#if directThreads.length === 0 && !searchQuery}
            <div class="p-4 text-center text-xs text-slate-500">
              Brak rozmów. Wpisz imię, nazwisko lub imię dziecka, aby napisać do kogoś z Twoich klas.
            </div>
          {:else}
            {#each visibleThreads as thread (thread.user_id)}
              <button
                onclick={() => selectDirectUser(thread)}
                class="w-full text-left p-3 transition-colors flex items-center gap-3 {selectedDirectUserId === thread.user_id ? 'bg-emerald-100 text-slate-900 border border-emerald-200' : 'text-slate-600 hover:bg-slate-100'}"
              >
                <div class="w-9 h-9 rounded-full bg-slate-50 text-slate-600 flex items-center justify-center font-bold text-xs shrink-0 border border-slate-200">
                  {thread.user_name.slice(0, 2).toUpperCase()}
                </div>
                <div class="truncate flex-1">
                  <div class="font-semibold text-sm truncate">{thread.user_name}</div>
                  <div class="text-xs text-slate-500 truncate">{thread.last_message || thread.email}</div>
                </div>
              </button>
            {/each}
          {/if}
        {/if}
      </div>
    </div>

    <!-- Right Pane: Messages View -->
    <div class="md:col-span-8 lg:col-span-9 flex flex-col h-full bg-white">
      <!-- Chat Header -->
      <div class="p-4 border-b border-slate-200 flex items-center justify-between bg-white">
        <div>
          {#if activeTab === 'classes'}
            {@const currentCls = classes.find((c) => c.id === selectedClassId)}
            <h2 class="text-base font-bold text-slate-900 flex items-center gap-2">
              <GraduationCap class="w-5 h-5 text-emerald-600" />
              {currentCls ? currentCls.name : 'Wybierz klasę'}
            </h2>
            <p class="text-xs text-slate-500">
              {currentCls?.school_name ? `${currentCls.school_name} • Skarbnik: ${currentCls.treasurer_name || '-'}` : 'Wiadomości widoczne dla wszystkich rodziców w klasie'}
            </p>
          {:else}
            <h2 class="text-base font-bold text-slate-900 flex items-center gap-2">
              <UserIcon class="w-5 h-5 text-emerald-600" />
              {selectedDirectUserName || 'Wybierz rozmówcę'}
            </h2>
            <p class="text-xs text-slate-500 truncate">
              {selectedDirectUserId && relationOf(selectedDirectUserId) ? relationOf(selectedDirectUserId) : 'Prywatna konwersacja'}
            </p>
          {/if}
        </div>
      </div>

      {#if error}
        <div class="mx-4 mt-3 p-2.5 bg-rose-100 border border-rose-200 text-rose-700 text-xs flex items-center justify-between">
          <span>{error}</span>
          <button onclick={() => (error = null)} class="text-rose-700 hover:text-slate-900 text-xs">&times;</button>
        </div>
      {/if}

      <!-- Messages Stream -->
      <div
        bind:this={messagesContainer}
        class="flex-1 p-4 overflow-y-auto space-y-4"
      >
        {#if messages.length === 0}
          <div class="h-full flex flex-col items-center justify-center text-center p-8 text-slate-500">
            <MessageSquare class="w-12 h-12 text-slate-700 mb-3" />
            <p class="text-sm font-medium">Brak wiadomości.</p>
            <p class="text-xs text-slate-600 mt-1">Napisz pierwszą wiadomość.</p>
          </div>
        {:else}
          {#each messages as msg}
            {@const isMe = msg.sender_id === auth.user?.id}
            <div class="flex items-start gap-3 {isMe ? 'flex-row-reverse' : ''}">
              <div class="w-8 h-8 rounded-full flex items-center justify-center text-xs font-bold shrink-0 {isMe ? 'bg-emerald-600 text-white' : 'bg-slate-50 text-slate-600 border border-slate-200'}">
                {(msg.sender_name || 'U').slice(0, 1).toUpperCase()}
              </div>

              <div class="max-w-[75%] space-y-1">
                <div class="flex items-center gap-2 text-xs {isMe ? 'justify-end' : ''}">
                  <span class="font-semibold text-slate-600">
                    {isMe ? 'Ty' : (msg.sender_name || 'Użytkownik')}
                  </span>
                  <span class="text-[10px] text-slate-500 flex items-center gap-1">
                    <Clock class="w-3 h-3" />
                    {formatTime(msg.created_at)}
                  </span>
                </div>

                <div class="p-3 text-sm leading-relaxed {isMe ? 'bg-emerald-600 text-white' : 'bg-slate-50 text-slate-800 border border-slate-200'}">
                  {msg.message}
                </div>
              </div>
            </div>
          {/each}
        {/if}
      </div>

      <!-- Input Bar -->
      <form
        onsubmit={handleSendMessage}
        class="p-4 border-t border-slate-200 bg-white flex items-center gap-3"
      >
        <input
          type="text"
          placeholder={activeTab === 'classes' ? 'Napisz na czacie klasowym...' : 'Napisz wiadomość prywatną...'}
          bind:value={newMessage}
          class="flex-1 px-4 py-2.5 bg-slate-50 border border-slate-200 text-slate-900 placeholder-slate-400 text-sm focus:outline-none focus:border-indigo-500"
        />
        <button
          type="submit"
          disabled={!newMessage.trim() || sending}
          class="px-5 py-2.5 bg-emerald-600 hover:bg-emerald-500 disabled:opacity-50 text-white font-semibold text-sm transition-colors flex items-center gap-2"
        >
          <span>Wyślij</span>
          <Send class="w-4 h-4" />
        </button>
      </form>
    </div>
  </div>
</div>
