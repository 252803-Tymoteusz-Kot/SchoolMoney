-- A class can be created by the administrator without a treasurer;
-- the treasurer is appointed later (POST /api/v1/admin/classes/{id}/treasurer).
ALTER TABLE classes ALTER COLUMN treasurer_id DROP NOT NULL;
