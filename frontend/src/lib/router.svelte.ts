// Minimal History-API router. The path and the query string are kept apart, so
// "/collections?id=..." still matches the "/collections" route.
function location(): { path: string; search: string } {
  if (typeof window === 'undefined') return { path: '/', search: '' };
  return { path: window.location.pathname, search: window.location.search };
}

class RouterState {
  currentPath = $state(location().path);
  search = $state(location().search);

  navigate(url: string): void {
    const target = new URL(url, window.location.origin);
    if (target.pathname === this.currentPath && target.search === this.search) return;
    window.history.pushState({}, '', target.pathname + target.search);
    this.currentPath = target.pathname;
    this.search = target.search;
  }

  /** Value of a query-string parameter of the current URL. */
  param(name: string): string | null {
    return new URLSearchParams(this.search).get(name);
  }

  /** Changes one query parameter in place (no new history entry, no route change). */
  setParam(name: string, value: string | null): void {
    const params = new URLSearchParams(this.search);
    if (value === null) params.delete(name);
    else params.set(name, value);
    const search = params.toString() ? `?${params}` : '';
    if (search === this.search) return;
    window.history.replaceState({}, '', this.currentPath + search);
    this.search = search;
  }

  matchRoute(route: string): boolean {
    if (route === '/') return this.currentPath === '/' || this.currentPath === '';
    return this.currentPath === route || this.currentPath.startsWith(`${route}/`);
  }

  init(): () => void {
    const sync = () => {
      const loc = location();
      this.currentPath = loc.path;
      this.search = loc.search;
    };
    sync();
    window.addEventListener('popstate', sync);
    return () => window.removeEventListener('popstate', sync);
  }
}

export const router = new RouterState();
