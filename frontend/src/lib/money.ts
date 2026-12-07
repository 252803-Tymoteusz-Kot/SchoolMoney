// Polish money formatting used across the UI: 1 234,50 zł
const fmt = new Intl.NumberFormat('pl-PL', { minimumFractionDigits: 2, maximumFractionDigits: 2 });

export function zl(value: number | null | undefined): string {
  return `${fmt.format(Number(value) || 0)} zł`;
}

/** Number only, Polish format (for "50,00 z 145,00 zł"). */
export function num(value: number | null | undefined): string {
  return fmt.format(Number(value) || 0);
}
