-- Clears all row data while keeping the schema intact.
-- Truncates every table in the public schema dynamically so the script never
-- goes stale when new migrations add tables. RESTART IDENTITY resets serials,
-- CASCADE follows foreign keys.

DO $$
DECLARE
  r RECORD;
BEGIN
  FOR r IN
    SELECT tablename
    FROM pg_tables
    WHERE schemaname = 'public'
  LOOP
    EXECUTE format('TRUNCATE TABLE public.%I RESTART IDENTITY CASCADE', r.tablename);
  END LOOP;
END
$$;
