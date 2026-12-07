-- Full reset: drops and recreates the public schema (schema + data).
-- WARNING: development / controlled deployment only.

DROP SCHEMA public CASCADE;
CREATE SCHEMA public;
