// Reactive Auth & App State for SchoolMoney using Svelte 5 Runes
import { api } from '../api/schoolmoney';
import type { User } from '../types';
import { membership } from './membership.svelte';

class AuthState {
  user = $state<User | null>(null);
  loading = $state<boolean>(true);
  error = $state<string | null>(null);

  get isAuthenticated(): boolean {
    return this.user !== null;
  }

  get isAdmin(): boolean {
    return Boolean(this.user?.roles?.includes('admin'));
  }

  /** Treasurer of at least one class. Derived from the live class list when it is loaded,
   *  so appointing / changing a treasurer is visible without reloading the page. */
  get isTreasurer(): boolean {
    if (this.isAdmin) return false;
    if (membership.loaded) return membership.classes.some((c) => c.is_treasurer);
    return Boolean(this.user?.roles?.includes('treasurer'));
  }

  get balance(): number {
    return this.user?.balance ?? 0;
  }

  async init(): Promise<void> {
    this.loading = true;
    this.error = null;
    try {
      this.user = await api.auth.me();
    } catch {
      this.user = null;
    } finally {
      this.loading = false;
    }
  }

  /**
   * Silent re-fetch of the profile (balance, roles, block status) used by the live sync.
   * An expired session or a blocked account logs the user out immediately.
   */
  async refresh(): Promise<void> {
    if (!this.user) return;
    try {
      this.user = await api.auth.me();
    } catch (err: unknown) {
      const status = (err as { status?: number }).status;
      if (status === 401 || status === 403) this.user = null;
    }
  }

  async login(email: string, pass: string): Promise<void> {
    this.loading = true;
    this.error = null;
    try {
      this.user = await api.auth.login({ email, password: pass });
    } catch (err: unknown) {
      this.error = (err as Error).message || 'Błąd logowania';
      throw err;
    } finally {
      this.loading = false;
    }
  }

  async logout(): Promise<void> {
    try {
      await api.auth.logout();
    } finally {
      this.user = null;
    }
  }

  updateBalance(newBalance: number): void {
    if (this.user) {
      this.user.balance = newBalance;
    }
  }

  setUser(u: User | null): void {
    this.user = u;
  }
}

export const auth = new AuthState();
