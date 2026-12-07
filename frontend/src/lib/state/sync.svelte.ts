// Live synchronisation of server-side changes (no manual page reload needed).
//
// Changes made by OTHER users (a treasurer approving a child, a new collection, an incoming
// transfer, a class owner appointing a treasurer...) are picked up by periodic polling and
// whenever the browser tab regains focus. Every view that shows server data reacts to
// `sync.tick` and silently reloads its data (without spinners). Own actions call
// `sync.notify()` so that the navbar, membership-gated tabs and other views update at once.
import { untrack } from 'svelte';
import { auth } from './auth.svelte';
import { membership } from './membership.svelte';

const POLL_INTERVAL_MS = 15_000;

class SyncState {
  /** Incremented on every refresh; views `$effect` on it to reload their data. */
  tick = $state(0);
  private running = false;

  /** Re-fetches the profile and class membership, then asks views to reload. */
  async notify(): Promise<void> {
    if (this.running || !auth.isAuthenticated) return;
    this.running = true;
    try {
      await auth.refresh();
      if (auth.isAuthenticated && !auth.isAdmin) await membership.refresh(true);
    } finally {
      this.running = false;
      this.tick++;
    }
  }

  /** Starts polling + focus/visibility listeners; returns the cleanup function. */
  start(): () => void {
    const onVisible = () => {
      if (document.visibilityState === 'visible') this.notify();
    };
    const timer = setInterval(() => {
      if (document.visibilityState === 'visible') this.notify();
    }, POLL_INTERVAL_MS);
    window.addEventListener('focus', onVisible);
    document.addEventListener('visibilitychange', onVisible);
    return () => {
      clearInterval(timer);
      window.removeEventListener('focus', onVisible);
      document.removeEventListener('visibilitychange', onVisible);
    };
  }
}

export const sync = new SyncState();

/**
 * Runs `load` again after every sync tick (skipping the first run, which the view performs
 * itself). Use inside a component: `onSync(() => load(true))`.
 */
export function onSync(load: () => void): void {
  let first = true;
  $effect(() => {
    void sync.tick;
    if (first) {
      first = false;
      return;
    }
    // untrack: only the tick may re-trigger the reload, not state read inside `load`.
    untrack(load);
  });
}
