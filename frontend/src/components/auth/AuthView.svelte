<script lang="ts">
  import { auth } from '../../lib/state/auth.svelte';
  import { router } from '../../lib/router.svelte';
  import AvatarPicker from '../layout/AvatarPicker.svelte';
  import { defaultAvatar } from '../../lib/avatars';
  import { api } from '../../lib/api/schoolmoney';
  import {
    Mail,
    Lock,
    Eye,
    EyeOff,
    User as UserIcon,
    Phone,
    Landmark,
    Sparkles,
    Shield,
    AlertCircle
  } from 'lucide-svelte';

  let mode = $state<'login' | 'register'>('login');
  let email = $state<string>('');
  let password = $state<string>('');
  let showPassword = $state<boolean>(false);

  // Register fields
  let name = $state<string>('');
  let surname = $state<string>('');
  let phone = $state<string>('');
  let external_iban = $state<string>('');
  let avatarUrl = $state<string>('');

  let loading = $state<boolean>(false);
  let error = $state<string | null>(null);

  async function handleSubmit(e: Event) {
    e.preventDefault();
    loading = true;
    error = null;
    try {
      if (mode === 'login') {
        await auth.login(email, password);
      } else {
        const user = await api.auth.register({
          email, password, name, surname, phone, external_iban,
          avatar_url: avatarUrl || defaultAvatar('parent', email),
        });
        auth.setUser(user);
      }
    } catch (err: unknown) {
      error = (err as Error).message || 'Operacja nie powiodła się';
    } finally {
      loading = false;
    }
  }

  async function demoLogin(demoEmail: string, demoPass: string) {
    email = demoEmail;
    password = demoPass;
    mode = 'login';
    error = null;
    loading = true;
    try {
      await auth.login(demoEmail, demoPass);
    } catch (err: unknown) {
      error = (err as Error).message || 'Błąd logowania';
    } finally {
      loading = false;
    }
  }

  function switchMode(m: 'login' | 'register') {
    mode = m;
    error = null;
  }

  const inputClass =
    'w-full pl-10 pr-4 py-2.5 bg-white border border-slate-300 text-sm font-medium text-slate-900 focus:ring-2 focus:ring-indigo-500 focus:outline-none transition';
  const labelClass = 'block text-sm font-medium text-slate-700 mb-1';
  const iconClass = 'w-4 h-4 text-slate-400 absolute left-3.5 top-1/2 -translate-y-1/2';
</script>

<main class="min-h-screen flex items-center justify-center px-4 py-10">
  <div class="w-full max-w-md">
    <div class="id-card px-8 pt-6 pb-6">
      <p class="text-xs text-slate-500">System obsługi składek i rozliczeń klasowych</p>
      <h1 class="text-4xl mt-1">SchoolMoney</h1>
      <p class="text-slate-700 mt-2 max-w-[34ch]">
        {mode === 'login'
          ? 'Logowanie do systemu składek i rozliczeń klasowych.'
          : 'Rejestracja nowego konta rodzica w systemie SchoolMoney.'}
      </p>
    </div>

    <div class="bg-white border border-t-0 border-slate-300 px-8 pt-6 pb-8 space-y-5">
      <!-- Mode switch -->
      <div class="flex gap-6 border-b border-slate-200" role="tablist">
        <button
          type="button"
          role="tab"
          aria-selected={mode === 'login'}
          onclick={() => switchMode('login')}
          class="pb-2 -mb-px border-b-2 text-sm transition-colors {mode === 'login' ? 'border-indigo-600 text-slate-900 font-semibold' : 'border-transparent text-slate-500 hover:text-slate-900'}"
        >
          Logowanie
        </button>
        <button
          type="button"
          role="tab"
          aria-selected={mode === 'register'}
          onclick={() => switchMode('register')}
          class="pb-2 -mb-px border-b-2 text-sm transition-colors {mode === 'register' ? 'border-indigo-600 text-slate-900 font-semibold' : 'border-transparent text-slate-500 hover:text-slate-900'}"
        >
          Rejestracja
        </button>
      </div>

      {#if error}
        <div class="p-3 bg-rose-50 border border-rose-200 text-rose-700 text-xs flex items-center gap-2">
          <AlertCircle class="w-4 h-4 shrink-0" />
          <span>{error}</span>
        </div>
      {/if}

      <form onsubmit={handleSubmit} class="space-y-4">
        {#if mode === 'register'}
          <div class="grid grid-cols-2 gap-3">
            <div>
              <label for="reg-name" class={labelClass}>Imię</label>
              <div class="relative">
                <input id="reg-name" type="text" required bind:value={name} placeholder="Anna" class={inputClass} />
                <UserIcon class={iconClass} />
              </div>
            </div>
            <div>
              <label for="reg-surname" class={labelClass}>Nazwisko</label>
              <div class="relative">
                <input id="reg-surname" type="text" required bind:value={surname} placeholder="Kowalska" class={inputClass} />
                <UserIcon class={iconClass} />
              </div>
            </div>
          </div>
          <div>
            <label for="reg-phone" class={labelClass}>Telefon</label>
            <div class="relative">
              <input id="reg-phone" type="tel" bind:value={phone} placeholder="+48 600 000 000" class={inputClass} />
              <Phone class={iconClass} />
            </div>
          </div>
          <AvatarPicker kind="parent" bind:value={avatarUrl} label="Avatar" />
          <div>
            <label for="reg-external-iban" class={labelClass}>Zewnętrzny rachunek (opcjonalnie)</label>
            <div class="relative">
              <input id="reg-external-iban" type="text" bind:value={external_iban} placeholder="PL99111122223333444455556666" class="{inputClass} font-mono" />
              <Landmark class={iconClass} />
            </div>
          </div>
        {/if}

        <div>
          <label for="auth-email" class={labelClass}>Adres e-mail</label>
          <div class="relative">
            <input id="auth-email" type="email" required bind:value={email} placeholder="twoj.email@szkola.pl" class={inputClass} />
            <Mail class={iconClass} />
          </div>
        </div>

        <div>
          <label for="auth-password" class={labelClass}>Hasło</label>
          <div class="relative">
            <input
              id="auth-password"
              type={showPassword ? 'text' : 'password'}
              required
              bind:value={password}
              placeholder="Wpisz hasło"
              class="{inputClass} pr-10"
            />
            <Lock class={iconClass} />
            <button
              type="button"
              onclick={() => (showPassword = !showPassword)}
              title={showPassword ? 'Ukryj hasło' : 'Pokaż hasło'}
              class="text-slate-400 hover:text-slate-600 absolute right-3.5 top-1/2 -translate-y-1/2 p-0.5"
            >
              {#if showPassword}<EyeOff class="w-4 h-4" />{:else}<Eye class="w-4 h-4" />{/if}
            </button>
          </div>
        </div>

        <button
          type="submit"
          disabled={loading}
          class="w-full py-2.5 bg-indigo-600 hover:bg-indigo-700 text-white font-semibold text-sm transition-colors disabled:opacity-50"
        >
          {#if loading}
            Chwila…
          {:else}
            {mode === 'login' ? 'Zaloguj się' : 'Załóż konto'}
          {/if}
        </button>
      </form>

      {#if mode === 'login'}
        <div class="pt-4 border-t border-dashed border-slate-300">
          <p class="text-sm text-slate-500 mb-2">Szybkie logowanie (konta demonstracyjne):</p>
          <div class="flex flex-wrap gap-2">
            <button
              type="button"
              onclick={() => demoLogin('jan.nowak@schoolmoney.local', 'password123')}
              class="px-3 py-1.5 border border-slate-300 hover:border-indigo-600 hover:text-indigo-700 text-sm text-slate-700 flex items-center gap-1.5 transition-colors"
            >
              <UserIcon class="w-4 h-4" />
              rodzic
            </button>
            <button
              type="button"
              onclick={() => demoLogin('anna.kowalska@schoolmoney.local', 'password123')}
              class="px-3 py-1.5 border border-slate-300 hover:border-indigo-600 hover:text-indigo-700 text-sm text-slate-700 flex items-center gap-1.5 transition-colors"
            >
              <Sparkles class="w-4 h-4" />
              skarbnik
            </button>
            <button
              type="button"
              onclick={() => demoLogin('admin@schoolmoney.local', 'admin123')}
              class="px-3 py-1.5 border border-slate-300 hover:border-indigo-600 hover:text-indigo-700 text-sm text-slate-700 flex items-center gap-1.5 transition-colors"
            >
              <Shield class="w-4 h-4" />
              administrator
            </button>
          </div>
        </div>
      {/if}
    </div>

    <div class="mt-4 text-center">
      <button
        type="button"
        onclick={() => router.navigate('/documentation')}
        class="text-xs text-slate-500 hover:text-indigo-600 underline transition-colors"
      >
        Dokumentacja techniczna projektu (OAS, Doxygen, Baza danych)
      </button>
    </div>
  </div>
</main>
