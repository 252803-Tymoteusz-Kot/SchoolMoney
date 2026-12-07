-- SchoolMoney – demo seed data (generated, internally consistent).
-- School year 2026/2027, "today" = mid-November 2026. Passwords are bcrypt-hashed via pgcrypto.
-- Demo logins: admin@schoolmoney.local / admin123, every other account / password123.
-- Every wallet balance = SUM(wallet_transactions.amount), every collection balance = payments - payouts.

TRUNCATE TABLE chat_messages, wallet_transactions, collection_invoices, collection_payouts,
               collection_payments, collections, class_memberships, children, classes,
               sessions, users_roles, users RESTART IDENTITY CASCADE;

INSERT INTO roles (name) VALUES ('admin'), ('treasurer'), ('parent') ON CONFLICT (name) DO NOTHING;

-- Users
INSERT INTO users (id, email, password_hash, name, surname, avatar_url, phone, iban, balance, external_iban, created_at, updated_at) VALUES
('3133f801-611a-48aa-94ec-2c2af3036928', 'admin@schoolmoney.local', crypt('admin123', gen_salt('bf', 8)), 'Paweł', 'Adamczyk', 'https://api.dicebear.com/7.x/avataaars/svg?seed=Adam', '+48 52 340 12 00', NULL, 0.00, '', '2026-08-20 09:00:00+01', '2026-08-20 09:00:00+01'),
('a14e1ee2-4014-4e79-b351-73c9d6420091', 'anna.kowalska@schoolmoney.local', crypt('password123', gen_salt('bf', 8)), 'Anna', 'Kowalska', 'https://api.dicebear.com/7.x/avataaars/svg?seed=Anna', '+48 601 284 913', 'PL34188000014683223348399155', 157.00, 'PL25102010267331179022646112', '2026-08-28 18:12:00+01', '2026-08-28 18:12:00+01'),
('9fabe10a-467b-4ec2-b46f-a730743024d1', 'tomasz.zielinski@schoolmoney.local', crypt('password123', gen_salt('bf', 8)), 'Tomasz', 'Zieliński', 'https://api.dicebear.com/7.x/avataaars/svg?seed=Tomasz', '+48 512 730 448', 'PL44188000012725225592001921', 260.00, 'PL11114020040772056932192823', '2026-08-30 20:41:00+01', '2026-08-30 20:41:00+01'),
('a1cc21a4-402c-4cd0-8488-e0b10db1d730', 'jan.nowak@schoolmoney.local', crypt('password123', gen_salt('bf', 8)), 'Jan', 'Nowak', 'https://api.dicebear.com/7.x/avataaars/svg?seed=Jan', '+48 693 115 207', 'PL72188000013523263615615324', 307.00, 'PL28105012140053623426009711', '2026-09-02 19:05:00+01', '2026-09-02 19:05:00+01'),
('4c9c9ffb-94d1-4294-8025-3028098d440e', 'magdalena.wisniewska@schoolmoney.local', crypt('password123', gen_salt('bf', 8)), 'Magdalena', 'Wiśniewska', 'https://api.dicebear.com/7.x/avataaars/svg?seed=Magda', '+48 728 402 991', 'PL13188000010419735958273499', 207.00, 'PL48249010449343320212282412', '2026-09-03 21:17:00+01', '2026-09-03 21:17:00+01'),
('a1c3ecac-2ee7-4ecd-a375-02f8138e46c2', 'piotr.kaminski@schoolmoney.local', crypt('password123', gen_salt('bf', 8)), 'Piotr', 'Kamiński', 'https://api.dicebear.com/7.x/avataaars/svg?seed=Piotr', '+48 504 663 120', 'PL52188000018956397329746161', 57.00, 'PL60160014627336684200422934', '2026-09-04 07:48:00+01', '2026-09-04 07:48:00+01'),
('3cfcbcb4-769d-4a66-a666-b21de9d5715f', 'karolina.lewandowska@schoolmoney.local', crypt('password123', gen_salt('bf', 8)), 'Karolina', 'Lewandowska', 'https://api.dicebear.com/7.x/avataaars/svg?seed=Kasia', '+48 667 948 305', 'PL43188000012351995228439526', 17.00, 'PL70102010260445302796169995', '2026-09-04 20:33:00+01', '2026-09-04 20:33:00+01'),
('f113a1c9-2c47-4a31-acfe-cdb62aafb525', 'michal.wojcik@schoolmoney.local', crypt('password123', gen_salt('bf', 8)), 'Michał', 'Wójcik', 'https://api.dicebear.com/7.x/avataaars/svg?seed=Marek', '+48 789 210 664', 'PL53188000017314158442523694', 39.50, 'PL17194010769260481642419946', '2026-09-06 12:02:00+01', '2026-09-06 12:02:00+01'),
('8589e4d6-2f9d-457a-b303-1a3a6bd40c5e', 'agnieszka.mazur@schoolmoney.local', crypt('password123', gen_salt('bf', 8)), 'Agnieszka', 'Mazur', 'https://api.dicebear.com/7.x/avataaars/svg?seed=Ola', '+48 535 871 042', 'PL49188000012365568494071440', 102.00, 'PL06114020041302585900065095', '2026-09-07 17:26:00+01', '2026-09-07 17:26:00+01'),
('bb8b91f4-2985-42df-8d28-fb8be1141f68', 'krzysztof.dabrowski@schoolmoney.local', crypt('password123', gen_salt('bf', 8)), 'Krzysztof', 'Dąbrowski', 'https://api.dicebear.com/7.x/avataaars/svg?seed=Bartek', '+48 600 457 812', 'PL63188000014699463168522476', 70.00, 'PL89105012149197263380243119', '2026-09-08 22:10:00+01', '2026-09-08 22:10:00+01'),
('ad2db7bc-9ded-433e-92aa-7f84f7d401e0', 'ewelina.krol@schoolmoney.local', crypt('password123', gen_salt('bf', 8)), 'Ewelina', 'Król', 'https://api.dicebear.com/7.x/avataaars/svg?seed=Ewa', '+48 516 309 778', 'PL81188000010852415611120621', 500.00, 'PL39249010445473591201808694', '2026-09-09 08:55:00+01', '2026-09-09 08:55:00+01');

INSERT INTO users_roles (user_id, role_id)
SELECT v.user_id::uuid, r.id FROM (VALUES
  ('3133f801-611a-48aa-94ec-2c2af3036928', 'admin'),
  ('a14e1ee2-4014-4e79-b351-73c9d6420091', 'treasurer'),
  ('a14e1ee2-4014-4e79-b351-73c9d6420091', 'parent'),
  ('9fabe10a-467b-4ec2-b46f-a730743024d1', 'treasurer'),
  ('9fabe10a-467b-4ec2-b46f-a730743024d1', 'parent'),
  ('a1cc21a4-402c-4cd0-8488-e0b10db1d730', 'parent'),
  ('4c9c9ffb-94d1-4294-8025-3028098d440e', 'parent'),
  ('a1c3ecac-2ee7-4ecd-a375-02f8138e46c2', 'parent'),
  ('3cfcbcb4-769d-4a66-a666-b21de9d5715f', 'parent'),
  ('f113a1c9-2c47-4a31-acfe-cdb62aafb525', 'parent'),
  ('8589e4d6-2f9d-457a-b303-1a3a6bd40c5e', 'parent'),
  ('bb8b91f4-2985-42df-8d28-fb8be1141f68', 'parent'),
  ('ad2db7bc-9ded-433e-92aa-7f84f7d401e0', 'parent')
) AS v(user_id, role) JOIN roles r ON r.name = v.role;

-- Classes (created by parents, Teams-like: each creator owns the class and appointed themself as treasurer)
INSERT INTO classes (id, name, school_name, description, access_code, treasurer_id, created_by, created_at) VALUES
('5d0dae88-cf9f-4e47-beb8-10461aadc901', 'Klasa 3A', 'Szkoła Podstawowa nr 12 im. Marii Konopnickiej w Bydgoszczy', 'Wychowawczyni: mgr Beata Dąbrowska. Rok szkolny 2026/2027, sala 14.', 'KLASA3A2026', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'a14e1ee2-4014-4e79-b351-73c9d6420091', '2026-08-29 10:00:00+01'),
('8377fb53-5ebb-4544-a5fb-78db6ae420ad', 'Klasa 1B (mat.-inf.)', 'V Liceum Ogólnokształcące w Bydgoszczy', 'Profil matematyczno-informatyczny. Wychowawca: mgr Robert Kaczmarek. Rok szkolny 2026/2027.', 'LICEUM1B', '9fabe10a-467b-4ec2-b46f-a730743024d1', '9fabe10a-467b-4ec2-b46f-a730743024d1', '2026-08-31 09:30:00+01');

-- Children
INSERT INTO children (id, parent_id, first_name, last_name, avatar_url, birth_date, created_at, updated_at) VALUES
('bcc816ec-eeab-425d-a7c9-d7bf726ae807', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'Alicja', 'Kowalska', 'https://api.dicebear.com/7.x/thumbs/svg?seed=Alicja', '2017-03-25', '2026-08-29 10:05:00+01', '2026-08-29 10:05:00+01'),
('e96ace0c-fe7b-4484-b761-9b73b18f88fb', 'a1cc21a4-402c-4cd0-8488-e0b10db1d730', 'Jakub', 'Nowak', 'https://api.dicebear.com/7.x/thumbs/svg?seed=Jakub', '2017-04-12', '2026-09-02 19:10:00+01', '2026-09-02 19:10:00+01'),
('d2ccfc71-9c91-4ba4-a839-708ab5d3e403', '4c9c9ffb-94d1-4294-8025-3028098d440e', 'Filip', 'Wiśniewski', 'https://api.dicebear.com/7.x/thumbs/svg?seed=Filip', '2017-01-20', '2026-09-03 21:20:00+01', '2026-09-03 21:20:00+01'),
('edb82c55-c3d3-4930-94ed-57bdf9442904', 'a1c3ecac-2ee7-4ecd-a375-02f8138e46c2', 'Szymon', 'Kamiński', 'https://api.dicebear.com/7.x/thumbs/svg?seed=Szymon', '2017-07-08', '2026-09-04 07:52:00+01', '2026-09-04 07:52:00+01'),
('34d570ff-3a7b-4d68-8266-64b63d74af5b', '3cfcbcb4-769d-4a66-a666-b21de9d5715f', 'Hanna', 'Lewandowska', 'https://api.dicebear.com/7.x/thumbs/svg?seed=Hania', '2017-05-30', '2026-09-04 20:40:00+01', '2026-09-04 20:40:00+01'),
('3c85673e-d17b-4eb9-a58c-ea439363a99c', 'f113a1c9-2c47-4a31-acfe-cdb62aafb525', 'Lena', 'Wójcik', 'https://api.dicebear.com/7.x/thumbs/svg?seed=Lena', '2017-10-02', '2026-09-06 12:06:00+01', '2026-09-06 12:06:00+01'),
('2ffd872f-1c3c-4be0-8ee8-63642cf05941', '8589e4d6-2f9d-457a-b303-1a3a6bd40c5e', 'Antoni', 'Mazur', 'https://api.dicebear.com/7.x/thumbs/svg?seed=Antek', '2017-08-19', '2026-09-07 17:30:00+01', '2026-09-07 17:30:00+01'),
('8dd2b560-e8e2-4eed-a203-ec161ba5cc08', '4c9c9ffb-94d1-4294-8025-3028098d440e', 'Zofia', 'Wiśniewska', 'https://api.dicebear.com/7.x/thumbs/svg?seed=Zofia', '2017-01-20', '2026-11-12 19:44:00+01', '2026-11-12 19:44:00+01'),
('aa854899-6633-4fd4-8e55-9493e1d184d1', '9fabe10a-467b-4ec2-b46f-a730743024d1', 'Oliwia', 'Zielińska', 'https://api.dicebear.com/7.x/thumbs/svg?seed=Pola', '2011-06-14', '2026-08-31 09:35:00+01', '2026-08-31 09:35:00+01'),
('9143596d-5ad7-488e-b9a0-f57ab53da0ba', 'a1cc21a4-402c-4cd0-8488-e0b10db1d730', 'Maja', 'Nowak', 'https://api.dicebear.com/7.x/thumbs/svg?seed=Maja', '2011-09-03', '2026-09-02 19:14:00+01', '2026-09-02 19:14:00+01'),
('eefb4359-a067-4922-9493-a8c34f9bb415', '3cfcbcb4-769d-4a66-a666-b21de9d5715f', 'Kacper', 'Lewandowski', 'https://api.dicebear.com/7.x/thumbs/svg?seed=Kuba', '2011-02-11', '2026-09-04 20:45:00+01', '2026-09-04 20:45:00+01'),
('5be10ad8-a62c-4eab-aa80-b7d9abc9c850', 'bb8b91f4-2985-42df-8d28-fb8be1141f68', 'Julia', 'Dąbrowska', 'https://api.dicebear.com/7.x/thumbs/svg?seed=Alicja', '2011-12-01', '2026-09-08 22:15:00+01', '2026-09-08 22:15:00+01'),
('c70bee30-b439-4a41-951d-87d5b56e9bdb', 'ad2db7bc-9ded-433e-92aa-7f84f7d401e0', 'Wiktor', 'Król', 'https://api.dicebear.com/7.x/thumbs/svg?seed=Leon', '2011-04-22', '2026-09-09 09:01:00+01', '2026-09-09 09:01:00+01');

-- Class memberships
INSERT INTO class_memberships (class_id, child_id, status, joined_at) VALUES
('5d0dae88-cf9f-4e47-beb8-10461aadc901', 'bcc816ec-eeab-425d-a7c9-d7bf726ae807', 'approved', '2026-08-29 10:05:00+01'),
('5d0dae88-cf9f-4e47-beb8-10461aadc901', 'e96ace0c-fe7b-4484-b761-9b73b18f88fb', 'approved', '2026-09-02 19:10:00+01'),
('5d0dae88-cf9f-4e47-beb8-10461aadc901', 'd2ccfc71-9c91-4ba4-a839-708ab5d3e403', 'approved', '2026-09-03 21:20:00+01'),
('5d0dae88-cf9f-4e47-beb8-10461aadc901', 'edb82c55-c3d3-4930-94ed-57bdf9442904', 'approved', '2026-09-04 07:52:00+01'),
('5d0dae88-cf9f-4e47-beb8-10461aadc901', '34d570ff-3a7b-4d68-8266-64b63d74af5b', 'approved', '2026-09-04 20:40:00+01'),
('5d0dae88-cf9f-4e47-beb8-10461aadc901', '3c85673e-d17b-4eb9-a58c-ea439363a99c', 'approved', '2026-09-06 12:06:00+01'),
('5d0dae88-cf9f-4e47-beb8-10461aadc901', '2ffd872f-1c3c-4be0-8ee8-63642cf05941', 'approved', '2026-09-07 17:30:00+01'),
('5d0dae88-cf9f-4e47-beb8-10461aadc901', '8dd2b560-e8e2-4eed-a203-ec161ba5cc08', 'pending', '2026-11-12 19:44:00+01'),
('8377fb53-5ebb-4544-a5fb-78db6ae420ad', 'aa854899-6633-4fd4-8e55-9493e1d184d1', 'approved', '2026-08-31 09:35:00+01'),
('8377fb53-5ebb-4544-a5fb-78db6ae420ad', '9143596d-5ad7-488e-b9a0-f57ab53da0ba', 'approved', '2026-09-02 19:14:00+01'),
('8377fb53-5ebb-4544-a5fb-78db6ae420ad', 'eefb4359-a067-4922-9493-a8c34f9bb415', 'approved', '2026-09-04 20:45:00+01'),
('8377fb53-5ebb-4544-a5fb-78db6ae420ad', '5be10ad8-a62c-4eab-aa80-b7d9abc9c850', 'approved', '2026-09-08 22:15:00+01'),
('8377fb53-5ebb-4544-a5fb-78db6ae420ad', 'c70bee30-b439-4a41-951d-87d5b56e9bdb', 'approved', '2026-09-09 09:01:00+01');

-- Collections (logo generated automatically by the client from the title)
INSERT INTO collections (id, class_id, author_id, title, description, logo_url, amount_per_child, start_date, end_date, iban, balance, is_closed, created_at, updated_at) VALUES
('5d507e6c-5988-444a-b811-812d7b4bb8a2', '5d0dae88-cf9f-4e47-beb8-10461aadc901', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'Wycieczka do Torunia – Muzeum Piernika i Planetarium', 'Jednodniowy wyjazd 4 grudnia 2026: Żywe Muzeum Piernika (warsztaty wypieku), seans w Planetarium Orbitarium, spacer po Starówce. W cenie: autokar, bilety wstępu, ubezpieczenie NNW i obiad.', '', 145.00, '2026-10-20', '2026-12-01', 'PL60188000020081012833262740', 197.50, false, '2026-10-20 18:30:00+01', '2026-10-20 18:30:00+01'),
('e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', '5d0dae88-cf9f-4e47-beb8-10461aadc901', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'Fundusz klasowy 2026/2027', 'Roczna składka na bieżące potrzeby klasy: Dzień Edukacji Narodowej, Mikołajki, Dzień Dziecka, materiały plastyczne i dyplomy na koniec roku.', '', 60.00, '2026-09-08', '2027-01-31', 'PL34188000021746896685143907', 274.60, false, '2026-09-08 20:00:00+01', '2026-09-08 20:00:00+01'),
('dd276a90-d300-4601-8e34-dfa74a431444', '5d0dae88-cf9f-4e47-beb8-10461aadc901', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'Spektakl „Calineczka” – Teatr Baj Pomorski', 'Wyjście do teatru 9 października 2026, przejazd tramwajem. Bilety grupowe opłacone, zbiórka rozliczona i zamknięta.', '', 38.00, '2026-09-15', '2026-10-05', 'PL03188000021638648413459066', 0.00, true, '2026-09-15 19:10:00+01', '2026-09-15 19:10:00+01'),
('ac61e373-d8c6-491b-94a2-1875e1ab0c59', '8377fb53-5ebb-4544-a5fb-78db6ae420ad', '9fabe10a-467b-4ec2-b46f-a730743024d1', 'Wycieczka do Gdańska – ECS i Westerplatte (2 dni)', 'Wyjazd 13–14 maja 2027: Europejskie Centrum Solidarności, Westerplatte, Muzeum II Wojny Światowej, nocleg w hostelu na Starym Mieście. Wpłaty możliwe w ratach do końca marca.', '', 390.00, '2026-10-01', '2027-03-31', 'PL22188000028697432905097118', 360.00, false, '2026-10-01 21:00:00+01', '2026-10-01 21:00:00+01'),
('057ecf13-10ef-4f52-9eb3-e4bb8bc5aa71', '8377fb53-5ebb-4544-a5fb-78db6ae420ad', '9fabe10a-467b-4ec2-b46f-a730743024d1', 'Fundusz klasowy – semestr zimowy', 'Składka semestralna: wyjście na lodowisko, upominki świąteczne, wydruki materiałów do zajęć projektowych.', '', 50.00, '2026-09-15', '2027-01-31', 'PL54188000022229374100193001', 200.00, false, '2026-09-15 20:20:00+01', '2026-09-15 20:20:00+01');

-- Collection payments (only parents pay for their own children)
INSERT INTO collection_payments (id, collection_id, payer_id, child_id, amount, paid_at, status) VALUES
('572cbfaa-695a-4aaf-a5ca-820e2bf269b0', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'bcc816ec-eeab-425d-a7c9-d7bf726ae807', 60.00, '2026-09-09 08:12:00+01', 'completed'),
('69549906-ec47-47fb-9c33-e5d0ce28166e', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', 'a1cc21a4-402c-4cd0-8488-e0b10db1d730', 'e96ace0c-fe7b-4484-b761-9b73b18f88fb', 60.00, '2026-09-09 21:40:00+01', 'completed'),
('a3e7e51a-f78b-4106-ae6f-226ce08325b7', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', '4c9c9ffb-94d1-4294-8025-3028098d440e', 'd2ccfc71-9c91-4ba4-a839-708ab5d3e403', 60.00, '2026-09-10 07:55:00+01', 'completed'),
('6b38b2a9-0678-4510-b651-1faa223e2878', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', '3cfcbcb4-769d-4a66-a666-b21de9d5715f', '34d570ff-3a7b-4d68-8266-64b63d74af5b', 60.00, '2026-09-11 20:03:00+01', 'completed'),
('16937de8-735f-4f0b-a00f-20cf63967064', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', 'a1c3ecac-2ee7-4ecd-a375-02f8138e46c2', 'edb82c55-c3d3-4930-94ed-57bdf9442904', 60.00, '2026-09-14 06:48:00+01', 'completed'),
('bec8c135-8643-4a44-980e-6c53033c5399', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', '8589e4d6-2f9d-457a-b303-1a3a6bd40c5e', '2ffd872f-1c3c-4be0-8ee8-63642cf05941', 60.00, '2026-09-18 17:25:00+01', 'completed'),
('9ea67294-8774-4c4a-a157-ade4a80977fe', 'dd276a90-d300-4601-8e34-dfa74a431444', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'bcc816ec-eeab-425d-a7c9-d7bf726ae807', 38.00, '2026-09-15 20:01:00+01', 'completed'),
('7284c0da-b0fc-44bd-8548-c0ddb35fd845', 'dd276a90-d300-4601-8e34-dfa74a431444', 'a1cc21a4-402c-4cd0-8488-e0b10db1d730', 'e96ace0c-fe7b-4484-b761-9b73b18f88fb', 38.00, '2026-09-16 19:33:00+01', 'completed'),
('cada1df2-3b25-4ec4-8fbc-15f97b5d7861', 'dd276a90-d300-4601-8e34-dfa74a431444', '4c9c9ffb-94d1-4294-8025-3028098d440e', 'd2ccfc71-9c91-4ba4-a839-708ab5d3e403', 38.00, '2026-09-17 08:14:00+01', 'completed'),
('5a1da107-d5d5-405d-a555-47f5e9b11c6a', 'dd276a90-d300-4601-8e34-dfa74a431444', 'a1c3ecac-2ee7-4ecd-a375-02f8138e46c2', 'edb82c55-c3d3-4930-94ed-57bdf9442904', 38.00, '2026-09-18 07:02:00+01', 'completed'),
('d5da62b5-4ef7-4847-85cf-19d9ec69d1e2', 'dd276a90-d300-4601-8e34-dfa74a431444', '3cfcbcb4-769d-4a66-a666-b21de9d5715f', '34d570ff-3a7b-4d68-8266-64b63d74af5b', 38.00, '2026-09-18 21:47:00+01', 'completed'),
('7ddf3a71-e998-471d-8102-e2a19aec5259', 'dd276a90-d300-4601-8e34-dfa74a431444', 'f113a1c9-2c47-4a31-acfe-cdb62aafb525', '3c85673e-d17b-4eb9-a58c-ea439363a99c', 38.00, '2026-09-22 12:30:00+01', 'completed'),
('ab0c134a-9492-4abb-b2e4-603e51a767b6', 'dd276a90-d300-4601-8e34-dfa74a431444', '8589e4d6-2f9d-457a-b303-1a3a6bd40c5e', '2ffd872f-1c3c-4be0-8ee8-63642cf05941', 38.00, '2026-09-25 18:05:00+01', 'completed'),
('91a22b11-6a3a-40b0-93e7-4dbe6225fb70', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'bcc816ec-eeab-425d-a7c9-d7bf726ae807', 145.00, '2026-10-20 19:02:00+01', 'completed'),
('46df1a3d-1daa-4fe4-a86c-fa5a077e6e85', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'a1cc21a4-402c-4cd0-8488-e0b10db1d730', 'e96ace0c-fe7b-4484-b761-9b73b18f88fb', 145.00, '2026-10-21 20:15:00+01', 'completed'),
('510ccbf1-4cd0-42c9-899a-aa58813a7f8a', '5d507e6c-5988-444a-b811-812d7b4bb8a2', '4c9c9ffb-94d1-4294-8025-3028098d440e', 'd2ccfc71-9c91-4ba4-a839-708ab5d3e403', 70.00, '2026-10-22 08:30:00+01', 'completed'),
('be000a5f-c0e9-4d32-a7df-255d25bf7077', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'a1c3ecac-2ee7-4ecd-a375-02f8138e46c2', 'edb82c55-c3d3-4930-94ed-57bdf9442904', 145.00, '2026-10-23 06:58:00+01', 'completed'),
('28852da7-b6e6-426b-893a-479c06b21205', '5d507e6c-5988-444a-b811-812d7b4bb8a2', '3cfcbcb4-769d-4a66-a666-b21de9d5715f', '34d570ff-3a7b-4d68-8266-64b63d74af5b', 145.00, '2026-10-26 21:12:00+01', 'completed'),
('9448898d-decd-4682-90dd-b0ceb0f2aedd', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'f113a1c9-2c47-4a31-acfe-cdb62aafb525', '3c85673e-d17b-4eb9-a58c-ea439363a99c', 72.50, '2026-10-30 14:40:00+01', 'completed'),
('9c313172-c30a-4d0b-b7b3-fcaee47a4afb', '5d507e6c-5988-444a-b811-812d7b4bb8a2', '4c9c9ffb-94d1-4294-8025-3028098d440e', 'd2ccfc71-9c91-4ba4-a839-708ab5d3e403', 75.00, '2026-11-06 19:22:00+01', 'completed'),
('b9574b6c-deb6-41f0-8790-ffe7a8f815f0', '057ecf13-10ef-4f52-9eb3-e4bb8bc5aa71', '9fabe10a-467b-4ec2-b46f-a730743024d1', 'aa854899-6633-4fd4-8e55-9493e1d184d1', 50.00, '2026-09-16 18:40:00+01', 'completed'),
('2bfecd51-0a6c-4fcf-8288-9d11f5d62c90', '057ecf13-10ef-4f52-9eb3-e4bb8bc5aa71', 'a1cc21a4-402c-4cd0-8488-e0b10db1d730', '9143596d-5ad7-488e-b9a0-f57ab53da0ba', 50.00, '2026-09-17 20:22:00+01', 'completed'),
('e01e5d43-6d5a-4ea9-84f4-18e331254f24', '057ecf13-10ef-4f52-9eb3-e4bb8bc5aa71', '3cfcbcb4-769d-4a66-a666-b21de9d5715f', 'eefb4359-a067-4922-9493-a8c34f9bb415', 50.00, '2026-09-19 10:05:00+01', 'completed'),
('cebfbaf1-4ce5-444a-9a15-b47e3ed95e5d', '057ecf13-10ef-4f52-9eb3-e4bb8bc5aa71', 'bb8b91f4-2985-42df-8d28-fb8be1141f68', '5be10ad8-a62c-4eab-aa80-b7d9abc9c850', 50.00, '2026-09-24 21:50:00+01', 'completed'),
('e6fe0e32-c036-41b5-b2a3-6beae881b54f', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', '9fabe10a-467b-4ec2-b46f-a730743024d1', 'aa854899-6633-4fd4-8e55-9493e1d184d1', 390.00, '2026-10-02 19:30:00+01', 'completed'),
('0658c4bc-7b7e-4f11-9726-442477ee3c66', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', '3cfcbcb4-769d-4a66-a666-b21de9d5715f', 'eefb4359-a067-4922-9493-a8c34f9bb415', 200.00, '2026-10-03 09:12:00+01', 'completed'),
('bd8a63be-66bd-4091-9423-5732a8d70918', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', 'a1cc21a4-402c-4cd0-8488-e0b10db1d730', '9143596d-5ad7-488e-b9a0-f57ab53da0ba', 200.00, '2026-10-05 20:45:00+01', 'completed'),
('c2e91c00-f9e4-475a-bbcb-deae90871d3e', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', 'ad2db7bc-9ded-433e-92aa-7f84f7d401e0', 'c70bee30-b439-4a41-951d-87d5b56e9bdb', 390.00, '2026-10-06 07:40:00+01', 'refunded'),
('df4a0d64-83ba-4bfd-a7e8-d8f6f7898838', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', 'bb8b91f4-2985-42df-8d28-fb8be1141f68', '5be10ad8-a62c-4eab-aa80-b7d9abc9c850', 130.00, '2026-10-15 22:05:00+01', 'completed'),
('46e732d0-e39c-4f82-9349-5a2c15e256f0', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', '3cfcbcb4-769d-4a66-a666-b21de9d5715f', 'eefb4359-a067-4922-9493-a8c34f9bb415', 190.00, '2026-11-03 21:00:00+01', 'completed');

-- Treasurer payouts
INSERT INTO collection_payouts (id, collection_id, treasurer_id, amount, description, created_at) VALUES
('fd4844f0-ecef-4fc4-a45c-87cf7dd0797f', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 85.40, 'Kwiaty i upominek dla wychowawczyni na Dzień Edukacji Narodowej', '2026-10-13 16:10:00+01'),
('7b4e96da-c19c-4ff8-8c18-9679c05349e7', 'dd276a90-d300-4601-8e34-dfa74a431444', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 266.00, 'Bilety grupowe na spektakl „Calineczka” (7 os.)', '2026-10-06 10:40:00+01'),
('559eb0a9-3ba2-4da4-b7dc-a976d05971dc', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 600.00, 'Zaliczka 50% za autokar (Trans-Tour Bydgoszcz)', '2026-11-09 11:20:00+01'),
('414bb63a-b089-4cff-bbeb-64d530e4a816', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', '9fabe10a-467b-4ec2-b46f-a730743024d1', 750.00, 'Zaliczka za nocleg – Hostel Mariacki Gdańsk', '2026-11-05 12:00:00+01');

-- Invoices / receipts for the payouts (PDF documents are generated by the client)
INSERT INTO collection_invoices (id, collection_id, uploader_id, title, amount, file_url, created_at) VALUES
('38556e05-996c-42f9-95c0-423339290fb8', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'Paragon nr 4471/2026 – Kwiaciarnia „Storczyk”, bukiet i upominek', 85.40, '', '2026-10-13 16:10:00+01'),
('b8a03aee-b5f4-43df-8d68-8873c5edb07c', 'dd276a90-d300-4601-8e34-dfa74a431444', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'Faktura VAT FV/BP/2026/1187 – Teatr Baj Pomorski, bilety grupowe 7 × 38 zł', 266.00, '', '2026-10-06 10:40:00+01'),
('737db4a4-55af-4249-833b-f157d3fc7abe', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'Faktura VAT 2026/11/0457 – Przewozy Autokarowe Trans-Tour, zaliczka 50% za przejazd', 600.00, '', '2026-11-09 11:20:00+01'),
('469a55af-0804-4d47-b4d4-40dbe4d3f9e1', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', '9fabe10a-467b-4ec2-b46f-a730743024d1', 'Faktura VAT 0912/10/2026 – Hostel Mariacki, zaliczka za 2 noclegi grupy', 750.00, '', '2026-11-05 12:00:00+01');

-- Wallet transaction log
INSERT INTO wallet_transactions (user_id, collection_id, type, amount, source_iban, destination_iban, description, created_at) VALUES
('a14e1ee2-4014-4e79-b351-73c9d6420091', NULL, 'topup', 400.00, 'PL25102010267331179022646112', 'PL34188000014683223348399155', 'Doładowanie konta przelewem z banku zewnętrznego', '2026-09-05 19:20:00+01'),
('a1cc21a4-402c-4cd0-8488-e0b10db1d730', NULL, 'topup', 800.00, 'PL28105012140053623426009711', 'PL72188000013523263615615324', 'Doładowanie konta przelewem z banku zewnętrznego', '2026-09-05 20:11:00+01'),
('4c9c9ffb-94d1-4294-8025-3028098d440e', NULL, 'topup', 450.00, 'PL48249010449343320212282412', 'PL13188000010419735958273499', 'Doładowanie konta przelewem z banku zewnętrznego', '2026-09-06 09:40:00+01'),
('a1c3ecac-2ee7-4ecd-a375-02f8138e46c2', NULL, 'topup', 300.00, 'PL60160014627336684200422934', 'PL52188000018956397329746161', 'Doładowanie konta przelewem z banku zewnętrznego', '2026-09-08 07:15:00+01'),
('3cfcbcb4-769d-4a66-a666-b21de9d5715f', NULL, 'topup', 700.00, 'PL70102010260445302796169995', 'PL43188000012351995228439526', 'Doładowanie konta przelewem z banku zewnętrznego', '2026-09-08 21:30:00+01'),
('a14e1ee2-4014-4e79-b351-73c9d6420091', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', 'collection_payment', -60.00, 'PL34188000014683223348399155', 'PL34188000021746896685143907', 'Opłata za zbiórkę „Fundusz klasowy 2026/2027”: Alicja Kowalska', '2026-09-09 08:12:00+01'),
('a1cc21a4-402c-4cd0-8488-e0b10db1d730', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', 'collection_payment', -60.00, 'PL72188000013523263615615324', 'PL34188000021746896685143907', 'Opłata za zbiórkę „Fundusz klasowy 2026/2027”: Jakub Nowak', '2026-09-09 21:40:00+01'),
('4c9c9ffb-94d1-4294-8025-3028098d440e', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', 'collection_payment', -60.00, 'PL13188000010419735958273499', 'PL34188000021746896685143907', 'Opłata za zbiórkę „Fundusz klasowy 2026/2027”: Filip Wiśniewski', '2026-09-10 07:55:00+01'),
('f113a1c9-2c47-4a31-acfe-cdb62aafb525', NULL, 'topup', 150.00, 'PL17194010769260481642419946', 'PL53188000017314158442523694', 'Doładowanie konta przelewem z banku zewnętrznego', '2026-09-10 13:02:00+01'),
('9fabe10a-467b-4ec2-b46f-a730743024d1', NULL, 'topup', 700.00, 'PL11114020040772056932192823', 'PL44188000012725225592001921', 'Doładowanie konta przelewem z banku zewnętrznego', '2026-09-10 18:05:00+01'),
('8589e4d6-2f9d-457a-b303-1a3a6bd40c5e', NULL, 'topup', 200.00, 'PL06114020041302585900065095', 'PL49188000012365568494071440', 'Doładowanie konta przelewem z banku zewnętrznego', '2026-09-11 16:44:00+01'),
('3cfcbcb4-769d-4a66-a666-b21de9d5715f', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', 'collection_payment', -60.00, 'PL43188000012351995228439526', 'PL34188000021746896685143907', 'Opłata za zbiórkę „Fundusz klasowy 2026/2027”: Hanna Lewandowska', '2026-09-11 20:03:00+01'),
('bb8b91f4-2985-42df-8d28-fb8be1141f68', NULL, 'topup', 250.00, 'PL89105012149197263380243119', 'PL63188000014699463168522476', 'Doładowanie konta przelewem z banku zewnętrznego', '2026-09-12 10:20:00+01'),
('ad2db7bc-9ded-433e-92aa-7f84f7d401e0', NULL, 'topup', 500.00, 'PL39249010445473591201808694', 'PL81188000010852415611120621', 'Doładowanie konta przelewem z banku zewnętrznego', '2026-09-12 19:58:00+01'),
('a1c3ecac-2ee7-4ecd-a375-02f8138e46c2', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', 'collection_payment', -60.00, 'PL52188000018956397329746161', 'PL34188000021746896685143907', 'Opłata za zbiórkę „Fundusz klasowy 2026/2027”: Szymon Kamiński', '2026-09-14 06:48:00+01'),
('a14e1ee2-4014-4e79-b351-73c9d6420091', 'dd276a90-d300-4601-8e34-dfa74a431444', 'collection_payment', -38.00, 'PL34188000014683223348399155', 'PL03188000021638648413459066', 'Opłata za zbiórkę „Spektakl „Calineczka” – Teatr Baj Pomorski”: Alicja Kowalska', '2026-09-15 20:01:00+01'),
('9fabe10a-467b-4ec2-b46f-a730743024d1', '057ecf13-10ef-4f52-9eb3-e4bb8bc5aa71', 'collection_payment', -50.00, 'PL44188000012725225592001921', 'PL54188000022229374100193001', 'Opłata za zbiórkę „Fundusz klasowy – semestr zimowy”: Oliwia Zielińska', '2026-09-16 18:40:00+01'),
('a1cc21a4-402c-4cd0-8488-e0b10db1d730', 'dd276a90-d300-4601-8e34-dfa74a431444', 'collection_payment', -38.00, 'PL72188000013523263615615324', 'PL03188000021638648413459066', 'Opłata za zbiórkę „Spektakl „Calineczka” – Teatr Baj Pomorski”: Jakub Nowak', '2026-09-16 19:33:00+01'),
('4c9c9ffb-94d1-4294-8025-3028098d440e', 'dd276a90-d300-4601-8e34-dfa74a431444', 'collection_payment', -38.00, 'PL13188000010419735958273499', 'PL03188000021638648413459066', 'Opłata za zbiórkę „Spektakl „Calineczka” – Teatr Baj Pomorski”: Filip Wiśniewski', '2026-09-17 08:14:00+01'),
('a1cc21a4-402c-4cd0-8488-e0b10db1d730', '057ecf13-10ef-4f52-9eb3-e4bb8bc5aa71', 'collection_payment', -50.00, 'PL72188000013523263615615324', 'PL54188000022229374100193001', 'Opłata za zbiórkę „Fundusz klasowy – semestr zimowy”: Maja Nowak', '2026-09-17 20:22:00+01'),
('a1c3ecac-2ee7-4ecd-a375-02f8138e46c2', 'dd276a90-d300-4601-8e34-dfa74a431444', 'collection_payment', -38.00, 'PL52188000018956397329746161', 'PL03188000021638648413459066', 'Opłata za zbiórkę „Spektakl „Calineczka” – Teatr Baj Pomorski”: Szymon Kamiński', '2026-09-18 07:02:00+01'),
('8589e4d6-2f9d-457a-b303-1a3a6bd40c5e', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', 'collection_payment', -60.00, 'PL49188000012365568494071440', 'PL34188000021746896685143907', 'Opłata za zbiórkę „Fundusz klasowy 2026/2027”: Antoni Mazur', '2026-09-18 17:25:00+01'),
('3cfcbcb4-769d-4a66-a666-b21de9d5715f', 'dd276a90-d300-4601-8e34-dfa74a431444', 'collection_payment', -38.00, 'PL43188000012351995228439526', 'PL03188000021638648413459066', 'Opłata za zbiórkę „Spektakl „Calineczka” – Teatr Baj Pomorski”: Hanna Lewandowska', '2026-09-18 21:47:00+01'),
('3cfcbcb4-769d-4a66-a666-b21de9d5715f', '057ecf13-10ef-4f52-9eb3-e4bb8bc5aa71', 'collection_payment', -50.00, 'PL43188000012351995228439526', 'PL54188000022229374100193001', 'Opłata za zbiórkę „Fundusz klasowy – semestr zimowy”: Kacper Lewandowski', '2026-09-19 10:05:00+01'),
('f113a1c9-2c47-4a31-acfe-cdb62aafb525', 'dd276a90-d300-4601-8e34-dfa74a431444', 'collection_payment', -38.00, 'PL53188000017314158442523694', 'PL03188000021638648413459066', 'Opłata za zbiórkę „Spektakl „Calineczka” – Teatr Baj Pomorski”: Lena Wójcik', '2026-09-22 12:30:00+01'),
('bb8b91f4-2985-42df-8d28-fb8be1141f68', '057ecf13-10ef-4f52-9eb3-e4bb8bc5aa71', 'collection_payment', -50.00, 'PL63188000014699463168522476', 'PL54188000022229374100193001', 'Opłata za zbiórkę „Fundusz klasowy – semestr zimowy”: Julia Dąbrowska', '2026-09-24 21:50:00+01'),
('8589e4d6-2f9d-457a-b303-1a3a6bd40c5e', 'dd276a90-d300-4601-8e34-dfa74a431444', 'collection_payment', -38.00, 'PL49188000012365568494071440', 'PL03188000021638648413459066', 'Opłata za zbiórkę „Spektakl „Calineczka” – Teatr Baj Pomorski”: Antoni Mazur', '2026-09-25 18:05:00+01'),
('9fabe10a-467b-4ec2-b46f-a730743024d1', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', 'collection_payment', -390.00, 'PL44188000012725225592001921', 'PL22188000028697432905097118', 'Opłata za zbiórkę „Wycieczka do Gdańska – ECS i Westerplatte (2 dni)”: Oliwia Zielińska', '2026-10-02 19:30:00+01'),
('3cfcbcb4-769d-4a66-a666-b21de9d5715f', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', 'collection_payment', -200.00, 'PL43188000012351995228439526', 'PL22188000028697432905097118', 'Opłata za zbiórkę „Wycieczka do Gdańska – ECS i Westerplatte (2 dni)”: Kacper Lewandowski', '2026-10-03 09:12:00+01'),
('a1cc21a4-402c-4cd0-8488-e0b10db1d730', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', 'collection_payment', -200.00, 'PL72188000013523263615615324', 'PL22188000028697432905097118', 'Opłata za zbiórkę „Wycieczka do Gdańska – ECS i Westerplatte (2 dni)”: Maja Nowak', '2026-10-05 20:45:00+01'),
('ad2db7bc-9ded-433e-92aa-7f84f7d401e0', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', 'collection_payment', -390.00, 'PL81188000010852415611120621', 'PL22188000028697432905097118', 'Opłata za zbiórkę „Wycieczka do Gdańska – ECS i Westerplatte (2 dni)”: Wiktor Król', '2026-10-06 07:40:00+01'),
('a14e1ee2-4014-4e79-b351-73c9d6420091', 'dd276a90-d300-4601-8e34-dfa74a431444', 'collection_withdrawal', 266.00, 'PL03188000021638648413459066', 'PL34188000014683223348399155', 'Wypłata ze zbiórki: Bilety grupowe na spektakl „Calineczka” (7 os.)', '2026-10-06 10:40:00+01'),
('a14e1ee2-4014-4e79-b351-73c9d6420091', NULL, 'external_transfer', -266.00, 'PL34188000014683223348399155', 'PL25102010267331179022646112', 'Przelew za bilety – FV/BP/2026/1187 (Teatr Baj Pomorski)', '2026-10-06 10:55:00+01'),
('a14e1ee2-4014-4e79-b351-73c9d6420091', 'e32b4a97-ad26-4bb9-8a1e-3b5d2701e094', 'collection_withdrawal', 85.40, 'PL34188000021746896685143907', 'PL34188000014683223348399155', 'Wypłata ze zbiórki: Kwiaty i upominek dla wychowawczyni na Dzień Edukacji Narodowej', '2026-10-13 16:10:00+01'),
('a14e1ee2-4014-4e79-b351-73c9d6420091', NULL, 'external_transfer', -85.40, 'PL34188000014683223348399155', 'PL25102010267331179022646112', 'Zwrot za zakup kwiatów na DEN (paragon 4471/2026)', '2026-10-13 16:25:00+01'),
('bb8b91f4-2985-42df-8d28-fb8be1141f68', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', 'collection_payment', -130.00, 'PL63188000014699463168522476', 'PL22188000028697432905097118', 'Opłata za zbiórkę „Wycieczka do Gdańska – ECS i Westerplatte (2 dni)”: Julia Dąbrowska', '2026-10-15 22:05:00+01'),
('ad2db7bc-9ded-433e-92aa-7f84f7d401e0', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', 'collection_refund', 390.00, 'PL22188000028697432905097118', 'PL81188000010852415611120621', 'Wycofanie wpłaty: Wiktor Król („Wycieczka do Gdańska – ECS i Westerplatte (2 dni)”)', '2026-10-19 18:10:00+01'),
('a14e1ee2-4014-4e79-b351-73c9d6420091', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'collection_payment', -145.00, 'PL34188000014683223348399155', 'PL60188000020081012833262740', 'Opłata za zbiórkę „Wycieczka do Torunia – Muzeum Piernika i Planetarium”: Alicja Kowalska', '2026-10-20 19:02:00+01'),
('a1cc21a4-402c-4cd0-8488-e0b10db1d730', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'collection_payment', -145.00, 'PL72188000013523263615615324', 'PL60188000020081012833262740', 'Opłata za zbiórkę „Wycieczka do Torunia – Muzeum Piernika i Planetarium”: Jakub Nowak', '2026-10-21 20:15:00+01'),
('4c9c9ffb-94d1-4294-8025-3028098d440e', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'collection_payment', -70.00, 'PL13188000010419735958273499', 'PL60188000020081012833262740', 'Opłata za zbiórkę „Wycieczka do Torunia – Muzeum Piernika i Planetarium”: Filip Wiśniewski', '2026-10-22 08:30:00+01'),
('a1c3ecac-2ee7-4ecd-a375-02f8138e46c2', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'collection_payment', -145.00, 'PL52188000018956397329746161', 'PL60188000020081012833262740', 'Opłata za zbiórkę „Wycieczka do Torunia – Muzeum Piernika i Planetarium”: Szymon Kamiński', '2026-10-23 06:58:00+01'),
('3cfcbcb4-769d-4a66-a666-b21de9d5715f', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'collection_payment', -145.00, 'PL43188000012351995228439526', 'PL60188000020081012833262740', 'Opłata za zbiórkę „Wycieczka do Torunia – Muzeum Piernika i Planetarium”: Hanna Lewandowska', '2026-10-26 21:12:00+01'),
('f113a1c9-2c47-4a31-acfe-cdb62aafb525', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'collection_payment', -72.50, 'PL53188000017314158442523694', 'PL60188000020081012833262740', 'Opłata za zbiórkę „Wycieczka do Torunia – Muzeum Piernika i Planetarium”: Lena Wójcik', '2026-10-30 14:40:00+01'),
('3cfcbcb4-769d-4a66-a666-b21de9d5715f', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', 'collection_payment', -190.00, 'PL43188000012351995228439526', 'PL22188000028697432905097118', 'Opłata za zbiórkę „Wycieczka do Gdańska – ECS i Westerplatte (2 dni)”: Kacper Lewandowski', '2026-11-03 21:00:00+01'),
('9fabe10a-467b-4ec2-b46f-a730743024d1', 'ac61e373-d8c6-491b-94a2-1875e1ab0c59', 'collection_withdrawal', 750.00, 'PL22188000028697432905097118', 'PL44188000012725225592001921', 'Wypłata ze zbiórki: Zaliczka za nocleg – Hostel Mariacki Gdańsk', '2026-11-05 12:00:00+01'),
('9fabe10a-467b-4ec2-b46f-a730743024d1', NULL, 'external_transfer', -750.00, 'PL44188000012725225592001921', 'PL11114020040772056932192823', 'Zaliczka za nocleg – FV 0912/10/2026 (Hostel Mariacki)', '2026-11-05 12:20:00+01'),
('4c9c9ffb-94d1-4294-8025-3028098d440e', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'collection_payment', -75.00, 'PL13188000010419735958273499', 'PL60188000020081012833262740', 'Opłata za zbiórkę „Wycieczka do Torunia – Muzeum Piernika i Planetarium”: Filip Wiśniewski', '2026-11-06 19:22:00+01'),
('a14e1ee2-4014-4e79-b351-73c9d6420091', '5d507e6c-5988-444a-b811-812d7b4bb8a2', 'collection_withdrawal', 600.00, 'PL60188000020081012833262740', 'PL34188000014683223348399155', 'Wypłata ze zbiórki: Zaliczka 50% za autokar (Trans-Tour Bydgoszcz)', '2026-11-09 11:20:00+01'),
('a14e1ee2-4014-4e79-b351-73c9d6420091', NULL, 'external_transfer', -600.00, 'PL34188000014683223348399155', 'PL25102010267331179022646112', 'Zaliczka za autokar – FV 2026/11/0457 (Trans-Tour)', '2026-11-09 11:35:00+01');

-- Chat (class rooms and private messages)
INSERT INTO chat_messages (class_id, sender_id, recipient_id, message, created_at) VALUES
('5d0dae88-cf9f-4e47-beb8-10461aadc901', 'a14e1ee2-4014-4e79-b351-73c9d6420091', NULL, 'Dzień dobry Państwu! Uruchomiłam zbiórkę na fundusz klasowy – 60 zł na cały rok. Szczegóły w zakładce Zbiórki.', '2026-09-08 20:05:00+01'),
('5d0dae88-cf9f-4e47-beb8-10461aadc901', '3cfcbcb4-769d-4a66-a666-b21de9d5715f', NULL, 'Dzień dobry, czy fundusz obejmuje też Mikołajki?', '2026-09-08 20:31:00+01'),
('5d0dae88-cf9f-4e47-beb8-10461aadc901', 'a14e1ee2-4014-4e79-b351-73c9d6420091', NULL, 'Tak, Mikołajki, Dzień Dziecka i dyplomy na koniec roku. Rozliczenie będzie widoczne w zakładce zbiórki.', '2026-09-08 20:40:00+01'),
('5d0dae88-cf9f-4e47-beb8-10461aadc901', 'a14e1ee2-4014-4e79-b351-73c9d6420091', NULL, 'Wycieczka do Torunia 4 grudnia potwierdzona. Koszt 145 zł, można wpłacać w ratach do 1 grudnia.', '2026-10-20 18:35:00+01'),
('5d0dae88-cf9f-4e47-beb8-10461aadc901', '4c9c9ffb-94d1-4294-8025-3028098d440e', NULL, 'Wpłaciłam pierwszą ratę za Filipa, drugą zrobię po wypłacie.', '2026-10-22 08:33:00+01'),
('5d0dae88-cf9f-4e47-beb8-10461aadc901', 'f113a1c9-2c47-4a31-acfe-cdb62aafb525', NULL, 'U nas podobnie – połowa teraz, reszta w listopadzie.', '2026-10-30 14:44:00+01'),
('5d0dae88-cf9f-4e47-beb8-10461aadc901', 'a14e1ee2-4014-4e79-b351-73c9d6420091', NULL, 'Zapłaciłam zaliczkę za autokar, faktura jest dostępna w szczegółach zbiórki.', '2026-11-09 11:40:00+01'),
('8377fb53-5ebb-4544-a5fb-78db6ae420ad', '9fabe10a-467b-4ec2-b46f-a730743024d1', NULL, 'Witam Państwa, zbiórka na Gdańsk ruszyła – 390 zł, raty do końca marca. Zaliczkę za hostel muszę wpłacić do 5 listopada.', '2026-10-01 21:05:00+01'),
('8377fb53-5ebb-4544-a5fb-78db6ae420ad', 'bb8b91f4-2985-42df-8d28-fb8be1141f68', NULL, 'Czy uczniowie będą mieli zapewnione wyżywienie?', '2026-10-02 07:12:00+01'),
('8377fb53-5ebb-4544-a5fb-78db6ae420ad', '9fabe10a-467b-4ec2-b46f-a730743024d1', NULL, 'Śniadanie i obiadokolacja w hostelu są w cenie, prowiant na drogę we własnym zakresie.', '2026-10-02 07:40:00+01'),
(NULL, 'ad2db7bc-9ded-433e-92aa-7f84f7d401e0', '9fabe10a-467b-4ec2-b46f-a730743024d1', 'Panie Tomaszu, wycofałam wpłatę za Wiktora, wpłacę całość w lutym. Mam nadzieję, że to nie problem.', '2026-10-19 18:14:00+01'),
(NULL, '9fabe10a-467b-4ec2-b46f-a730743024d1', 'ad2db7bc-9ded-433e-92aa-7f84f7d401e0', 'Oczywiście, termin jest do 31 marca. Dziękuję za informację.', '2026-10-19 19:02:00+01'),
(NULL, 'a1cc21a4-402c-4cd0-8488-e0b10db1d730', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'Pani Anno, czy na wycieczkę do Torunia dzieci muszą zabrać legitymacje?', '2026-10-24 20:10:00+01'),
(NULL, 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'a1cc21a4-402c-4cd0-8488-e0b10db1d730', 'Tak, legitymacja szkolna jest potrzebna do biletu ulgowego w Planetarium.', '2026-10-24 20:26:00+01'),
(NULL, '3133f801-611a-48aa-94ec-2c2af3036928', 'a14e1ee2-4014-4e79-b351-73c9d6420091', 'Dzień dobry, potwierdzamy zmianę numeru telefonu w Pani profilu. W razie problemów z kontem prosimy o wiadomość.', '2026-11-10 09:15:00+01'),
(NULL, '3133f801-611a-48aa-94ec-2c2af3036928', '9fabe10a-467b-4ec2-b46f-a730743024d1', 'Dzień dobry, odblokowaliśmy Pana konto po zgłoszeniu z 9 listopada. Prosimy o zmianę hasła przy najbliższym logowaniu.', '2026-11-10 09:20:00+01');
