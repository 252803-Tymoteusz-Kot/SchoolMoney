const API_BASE = import.meta.env.VITE_API_BASE_URL ?? '';
const DEFAULT_TIMEOUT_MS = 10_000;
export const UPLOAD_TIMEOUT_MS = 60_000;

export function buildApiUrl(path: string): string {
  if (!API_BASE) return path;
  if (path.startsWith(API_BASE)) return path;
  return `${API_BASE}${path.startsWith('/') ? '' : '/'}${path}`;
}

export class ApiError extends Error {
  constructor(
    public readonly status: number,
    message: string
  ) {
    super(message);
    this.name = 'ApiError';
  }
}

export class ApiTimeoutError extends Error {
  constructor(public readonly timeoutMs: number) {
    super(`Przekroczono czas oczekiwania na odpowiedź serwera (${Math.round(timeoutMs / 1000)} s).`);
    this.name = 'ApiTimeoutError';
  }
}

function createCombinedSignal(signal: AbortSignal | null | undefined, timeoutMs: number) {
  const controller = new AbortController();
  let timedOut = false;

  const abortFromCaller = () => controller.abort(signal?.reason);
  if (signal?.aborted) abortFromCaller();
  else signal?.addEventListener('abort', abortFromCaller, { once: true });

  const timeoutId = setTimeout(() => {
    timedOut = true;
    controller.abort();
  }, timeoutMs);

  return {
    signal: controller.signal,
    didTimeOut: () => timedOut,
    cleanup: () => {
      clearTimeout(timeoutId);
      signal?.removeEventListener('abort', abortFromCaller);
    },
  };
}

export function isAbortError(error: unknown): boolean {
  return error instanceof DOMException && error.name === 'AbortError';
}

export function apiErrorMessage(error: unknown, fallback = 'Nie udało się pobrać danych.'): string {
  if (error instanceof ApiTimeoutError || error instanceof ApiError) return error.message || fallback;
  if (error instanceof TypeError) return 'Nie można połączyć się z backendem.';
  if (error instanceof Error) return error.message || fallback;
  return fallback;
}

function statusFallback(status: number, statusText: string): string {
  if (status === 400) return 'Serwer odrzucił niepoprawne dane.';
  if (status === 401) return 'Sesja wygasła. Zaloguj się ponownie.';
  if (status === 403) return 'Nie masz uprawnień do wykonania tej operacji.';
  if (status === 404) return 'Nie znaleziono żądanego zasobu.';
  if (status === 409) return 'Operacja powoduje konflikt z aktualnym stanem danych.';
  if (status >= 500) return 'Backend nie może teraz obsłużyć tego żądania.';
  return statusText || 'Żądanie nie powiodło się.';
}

export async function apiFetch(
  path: string,
  options: RequestInit = {},
  timeoutMs = DEFAULT_TIMEOUT_MS
): Promise<Response> {
  const combined = createCombinedSignal(options.signal, timeoutMs);
  try {
    return await fetch(buildApiUrl(path), {
      ...options,
      credentials: 'include',
      signal: combined.signal,
    });
  } catch (error) {
    if (combined.didTimeOut()) throw new ApiTimeoutError(timeoutMs);
    throw error;
  } finally {
    combined.cleanup();
  }
}

export async function apiRequest<T>(
  path: string,
  options: RequestInit = {},
  timeoutMs = DEFAULT_TIMEOUT_MS
): Promise<T> {
  const headers = new Headers(options.headers);
  const isFormData = typeof FormData !== 'undefined' && options.body instanceof FormData;

  if (options.body && !isFormData && !headers.has('Content-Type')) {
    headers.set('Content-Type', 'application/json');
  }

  const combined = createCombinedSignal(options.signal, timeoutMs);
  try {
    const response = await fetch(buildApiUrl(path), {
      ...options,
      credentials: 'include',
      headers,
      signal: combined.signal,
    });
    const text = response.status === 204 ? '' : await response.text();

    if (!response.ok) {
      let message = statusFallback(response.status, response.statusText);
      if (text) {
        try {
          const body = JSON.parse(text) as { message?: string; error?: string };
          message = body.message ?? body.error ?? message;
        } catch {
          // Preserve the status-specific message for a non-JSON error response.
        }
      }
      throw new ApiError(response.status, message);
    }

    if (!text) return undefined as T;
    try {
      return JSON.parse(text) as T;
    } catch {
      throw new ApiError(response.status, 'Serwer zwrócił niepoprawną odpowiedź JSON.');
    }
  } catch (error) {
    if (combined.didTimeOut()) throw new ApiTimeoutError(timeoutMs);
    throw error;
  } finally {
    combined.cleanup();
  }
}
