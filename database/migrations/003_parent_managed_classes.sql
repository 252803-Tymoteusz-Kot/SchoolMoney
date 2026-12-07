-- SchoolMoney migration 003: parent-managed classes (Teams-like model).
--
-- * Every parent can create a class. The creator becomes its owner (classes.created_by)
--   and may appoint the treasurer: themself or another parent of the class.
-- * The administrator only manages user accounts: no classes, treasurers, collections,
--   reports or statistics, and no virtual (iban/balance) or real (external_iban) bank account.
-- * Collections are no longer moderated (blocked) by the administrator.

-- Class owner (creator). Existing classes are owned by their current treasurer.
ALTER TABLE classes ADD COLUMN IF NOT EXISTS created_by UUID REFERENCES users(id) ON DELETE SET NULL;
UPDATE classes SET created_by = treasurer_id WHERE created_by IS NULL AND treasurer_id IS NOT NULL;
CREATE INDEX IF NOT EXISTS idx_classes_created_by ON classes(created_by);

-- The administrator has no bank accounts: IBAN becomes optional (NULL for admins).
ALTER TABLE users ALTER COLUMN iban DROP NOT NULL;
UPDATE users u SET iban = NULL, balance = 0, external_iban = ''
WHERE EXISTS (SELECT 1 FROM users_roles ur JOIN roles r ON r.id = ur.role_id
              WHERE ur.user_id = u.id AND r.name = 'admin');

-- Administrators no longer block collections.
ALTER TABLE collections DROP COLUMN IF EXISTS is_blocked;
