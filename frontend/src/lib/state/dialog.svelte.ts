// Promise-based confirmation dialog styled like the rest of the UI.
// Replaces the browser's native confirm() popup ("<host> says ...").
//
//   if (!(await confirmDialog({ title: 'Wycofać wpłatę?', message: '...', danger: true }))) return;

export interface ConfirmOptions {
  title: string;
  message?: string;
  confirmLabel?: string;
  cancelLabel?: string;
  /** Destructive action: the confirm button is rendered in the "rust red" accent. */
  danger?: boolean;
}

class DialogState {
  current = $state<(ConfirmOptions & { resolve: (ok: boolean) => void }) | null>(null);

  open(options: ConfirmOptions): Promise<boolean> {
    // A second dialog replaces the first one (the first resolves as "cancel").
    this.current?.resolve(false);
    return new Promise<boolean>((resolve) => {
      this.current = { ...options, resolve };
    });
  }

  close(result: boolean): void {
    const c = this.current;
    this.current = null;
    c?.resolve(result);
  }
}

export const dialog = new DialogState();

export function confirmDialog(options: ConfirmOptions): Promise<boolean> {
  return dialog.open(options);
}
