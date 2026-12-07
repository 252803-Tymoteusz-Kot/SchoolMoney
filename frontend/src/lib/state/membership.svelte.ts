// Which classes the logged-in user belongs to (owner/creator, treasurer, or parent of an APPROVED child).
// Used to show the "join a class" panel and to gate class-dependent tabs.
import { api } from '../api/schoolmoney';
import type { SchoolClass } from '../types';

class MembershipState {
  classes = $state<SchoolClass[]>([]);
  loaded = $state<boolean>(false);

  get hasClass(): boolean {
    return this.classes.length > 0;
  }

  /** @param keepOnError silent background refresh: keep the last known list on network errors. */
  async refresh(keepOnError = false): Promise<void> {
    try {
      this.classes = await api.classes.list();
    } catch {
      if (!keepOnError) this.classes = [];
    } finally {
      this.loaded = true;
    }
  }

  reset(): void {
    this.classes = [];
    this.loaded = false;
  }
}

export const membership = new MembershipState();
