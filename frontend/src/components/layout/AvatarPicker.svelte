<script lang="ts">
  import { Check } from 'lucide-svelte';
  import { PARENT_AVATARS, CHILD_AVATARS } from '../../lib/avatars';

  let {
    value = $bindable(''),
    kind = 'parent',
    label = 'Avatar',
  }: { value?: string; kind?: 'parent' | 'child'; label?: string } = $props();

  const options = $derived(kind === 'parent' ? PARENT_AVATARS : CHILD_AVATARS);
</script>

<div>
  <span class="block text-sm font-medium text-slate-700 mb-1">{label}</span>
  <div class="grid grid-cols-6 gap-2 max-w-sm" role="radiogroup" aria-label={label}>
    {#each options as url, i (url)}
      <button
        type="button"
        role="radio"
        aria-checked={value === url}
        aria-label="Avatar {i + 1}"
        onclick={() => (value = url)}
        class="relative aspect-square border-2 bg-slate-50 overflow-hidden transition {value === url
          ? 'border-indigo-600 ring-2 ring-indigo-200'
          : 'border-slate-200 hover:border-indigo-300'}"
      >
        <img src={url} alt="" class="w-full h-full object-cover" loading="lazy" />
        {#if value === url}
          <span class="absolute top-0.5 right-0.5 w-4 h-4 rounded-full bg-indigo-600 text-white flex items-center justify-center">
            <Check class="w-3 h-3" />
          </span>
        {/if}
      </button>
    {/each}
  </div>
</div>
