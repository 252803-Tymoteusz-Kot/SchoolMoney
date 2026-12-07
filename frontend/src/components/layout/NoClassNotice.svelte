<script lang="ts">
  import { router } from '../../lib/router.svelte';
  import { School } from 'lucide-svelte';
</script>

<div class="max-w-lg mx-auto mt-10 p-8 bg-white border border-slate-200/80 text-center space-y-3">
  <div class="w-14 h-14 mx-auto bg-indigo-50 text-indigo-600 flex items-center justify-center">
    <School class="w-7 h-7" />
  </div>
  <h2 class="text-lg font-bold text-slate-900">Brak przypisania do aktywnej klasy</h2>
  <p class="text-sm text-slate-500">
    Aby uzyskać dostęp do zbiórek, raportów i czatu klasy, przypisz dziecko kodem dostępu od skarbnika albo załóż
    własną klasę i zostań jej skarbnikiem.
  </p>
  <div class="flex flex-wrap justify-center gap-2">
    <button
      type="button"
      onclick={() => router.navigate('/')}
      class="inline-flex items-center gap-2 px-5 py-2.5 bg-indigo-600 hover:bg-indigo-700 text-white text-sm font-bold transition whitespace-nowrap"
    >
      Dołącz kodem dostępu
    </button>
    <button
      type="button"
      onclick={() => router.navigate('/classes')}
      class="inline-flex items-center gap-2 px-5 py-2.5 border border-slate-300 hover:bg-slate-100 text-slate-800 text-sm font-bold transition whitespace-nowrap"
    >
      Załóż klasę
    </button>
  </div>
</div>
