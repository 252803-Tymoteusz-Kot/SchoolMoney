# SchoolMoney — Technical Architecture & Documentation

<h1 align="center">SchoolMoney — School Funds & Collection Management</h1>
<p align="center">
  <em>Comprehensive technical documentation for SchoolMoney — a modern fullstack web platform for managing school fees, class collections, virtual wallets, and financial transparency.</em>
</p>

---

## Table of Contents
1. [Overview](#1-overview)
2. [High-Level Architecture](#2-high-level-architecture)
3. [Technology Stack](#3-technology-stack)
4. [Repository Layout](#4-repository-layout)
5. [Backend Architecture](#5-backend-architecture)
   - 5.1 [HTTPS Engine (`https_server.c`)](#51-https-engine)
   - 5.2 [REST API Dispatcher (`schoolmoney_srv.c`)](#52-rest-api-dispatcher)
   - 5.3 [Data-Access Layer (`db_api.c`)](#53-data-access-layer)
6. [Database Schema & Migrations](#6-database-schema--migrations)
7. [HTTP / REST API Endpoints](#7-http--rest-api-endpoints)
8. [Frontend Single Page Application](#8-frontend-single-page-application)
9. [Authentication & Security](#9-authentication--security)
10. [Local Development, Tasks & Operations](#10-local-development-tasks--operations)

---

## 1. Overview
**SchoolMoney** solves the problem of informal, error-prone cash collection in primary and secondary schools. It provides a structured, transparent, and auditable accounting platform that works like **Microsoft Teams + collections**: parents create and run their own classes, the platform administrator only takes care of user accounts.

- **Parents** create classes (becoming the class **owner / founder**), enroll children using class access codes, pay fees from their virtual wallet, request refunds before collection closure, and view transparent audit logs of every penny spent.
- **Class owner (Założyciel)** – any parent who created a class. The owner appoints the **treasurer** – themself or any other parent of an approved child of the class – and can change the treasurer at any time. The owner can also approve/reject enrolments and edit the class.
- **Treasurers (Skarbnik)** – appointed per class by its owner. Only the treasurer creates collections with per-child fee targets, tracks incoming payments, requests payouts, records invoices/receipts and closes settled collections. The `treasurer` role is granted and revoked automatically, depending on whether the user currently treasures at least one class.
- **Administrators** only manage user accounts (search, block/unblock) and answer support messages. The administrator **cannot** appoint treasurers, has **no** view of classes, treasurers, collections, reports or statistics, and has **no** virtual or real bank account.

The entire system is designed for strictly **local execution** without third-party cloud banking dependencies (payment flows are realistically simulated and recorded in local ledgers).

### 1.1 Roles & permissions matrix

| Action | Parent | Class owner | Class treasurer | Administrator |
|---|:-:|:-:|:-:|:-:|
| Create a class | ✔ | – | – | ✘ |
| Appoint / change the class treasurer | – | ✔ | ✘ | ✘ |
| Edit class, approve / reject / remove children | – | ✔ | ✔ | ✘ |
| Create and manage collections (payout, deposit, invoices, close) | – | – | ✔ | ✘ |
| Pay fees, request refunds | ✔ | ✔ | ✔ | ✘ |
| Reports (collection / child / class) | own children | ✔ | ✔ | ✘ |
| Virtual wallet and external bank account | ✔ | ✔ | ✔ | ✘ |
| Class chat | members | ✔ | ✔ | ✘ |
| Private messages | ✔ | ✔ | ✔ | ✔ |
| List / block / unblock user accounts | ✘ | ✘ | ✘ | ✔ |

---

## 2. High-Level Architecture
SchoolMoney is designed as a three-tier local architecture:
```
[ Browser / Client ] (Svelte 5 SPA + TailwindCSS)
         ▲
         │ HTTPS / JSON (Port 8443)  [with HTTP 308 redirect on Port 8080]
         ▼
[ SchoolMoney Server ] (C23 Async Server: io_uring + OpenSSL TLS 1.3 + libcJSON)
         ▲
         │ PostgreSQL libpq TCP (Port 5432)
         ▼
[ PostgreSQL DB ] (schoolmoney database, relational schema, triggers, seed data)
```

---

## 3. Technology Stack

| Component | Technology | Rationale |
|---|---|---|
| **Backend Language** | C23 (GNU GCC 14+) | Maximum speed, zero runtime overhead, modern C standard. |
| **I/O Subsystem** | Linux `io_uring` | Kernel-space asynchronous submission and completion ring for high concurrency. |
| **TLS / Crypto** | OpenSSL 3.0+ | Modern TLS 1.3 protocol handling and secure cryptographic randomness. |
| **JSON Parser** | libcJSON | Lightweight, fast in-memory JSON document generation and parsing. |
| **Database** | PostgreSQL 17 / 15+ | Relational integrity, ACID transactions, UUID keys (`pgcrypto`), cascading constraints. |
| **Database Driver** | `libpq` | Official PostgreSQL client library for parameterized SQL execution. |
| **Frontend Framework** | Svelte 5 | Reactive UI powered by Runes (`$state`, `$derived`, `$effect`, `$props`). |
| **Styling** | TailwindCSS v4 | Light, card-based UI (white cards, slate text, indigo accent) following the SchoolMoney design mockup. |
| **Build Tools** | CMake + Ninja (Backend), Bun + Vite (Frontend) | Sub-second compilation and instantaneous feedback loops. |
| **Specification** | OpenAPI 3.0.4 | Modular REST documentation served live at `/api/v1/specification`. |

---

## 4. Repository Layout

```
.
├── api/                           # OpenAPI 3.0 modular specification
│   ├── SchoolMoney_API_1.0.0.json # Modular root specification ($ref index)
│   ├── SchoolMoney_API_1.0.0_onefile.json # Aggregated single-file bundle
│   └── oas/paths/path/            # Path definitions split by domain
├── backend/                       # C23 backend source code
│   ├── .certificates/             # Self-signed dev TLS cert, generated by setup/gen_cert.bash (git-ignored)
│   ├── cmake/                     # CMake configuration and Ninja build directory
│   ├── doxygen/                   # Doxygen documentation configuration
│   ├── include/
│   │   └── https_server.h         # Public interface for HTTP server core
│   └── src/
│       ├── https_server.c         # io_uring + OpenSSL async server engine
│       ├── db_api.h               # Data-access layer declarations
│       ├── db_api.c               # libpq database implementation
│       └── schoolmoney_srv.c      # REST API router, handlers, sessions & main entrypoint
├── database/                      # Database scripts & DB Designer schema
│   ├── SchoolMoney_Database_1.0.0.json # DB Designer root consolidated schema
│   ├── dbdesigner/                # Modular DB Designer components
│   │   ├── tables/                # 13 table schema JSON definitions
│   │   ├── relationships.json     # Foreign key and cascade definitions
│   │   └── indexes.json           # Index definitions
│   ├── migrations/                # Versioned SQL migrations
│   │   ├── 001_init_schoolmoney.sql
│   │   ├── 002_optional_class_treasurer.sql
│   │   └── 003_parent_managed_classes.sql
│   ├── seeds/                     # Realistic seed data for demo/testing
│   │   └── seed.sql
│   ├── reset.sql                  # Schema drop script
│   └── clear_data.sql             # Table truncation script
├── frontend/                      # Svelte 5 Single Page Application
│   ├── config/                    # Vite and TypeScript configurations
│   ├── src/
│   │   ├── components/            # Views: Auth, Dashboard, Children, Classes,
│   │   │   │                      # Collections, Wallet, Reports, Chat, Admin
│   │   ├── components/layout/     # Navbar, ConfirmDialog (in-app confirmation popup), modals
│   │   │   └── documentation/     # Documentation views: Hub, DB Schema, Doxygen API, OAS Spec
│   │   ├── lib/                   # Router, state, API client, TypeScript types
│   │   └── index.html             # HTML shell
│   └── build/                     # Production static asset output
├── setup/                         # Local operation and runner scripts
│   ├── dbsetup.bash               # Migrate + seed database
│   ├── dbreset.bash               # Drop + re-migrate + re-seed
│   ├── clear_data.bash            # Truncate tables
│   ├── gen_cert.bash              # Generate self-signed TLS certificate if missing
│   └── run_local.bash             # Launch application locally
├── .vscode/                       # Editor tasks and debugging profiles
│   ├── tasks.json                 # One-click tasks for build, db, run
│   └── launch.json                # GDB backend debugger
├── SchoolMoney_Documentation.pdf  # PDF export of this document
├── SchoolMoney_API_Endpoints.pdf  # PDF export of the OpenAPI endpoints
├── SchoolMoney_Database_Schema.pdf # PDF export of the database schema
├── bootstrap.bash                 # Automated environment provisioning script
└── README.md                      # Developer instructions & demo credentials
```

---

## 5. Backend Architecture

### 5.1 HTTPS Engine (`https_server.c`)
- Uses Linux kernel **`io_uring`** for asynchronous event submission.
- Handles OpenSSL TLS handshakes directly in worker threads using non-blocking memory BIOs (`BIO_s_mem`).
- Automatically spawns a background thread listening on HTTP (port 8080 by default) that issues `308 Permanent Redirect` to the HTTPS port.
- Serves static files directly from `frontend/build` with standard MIME detection (`text/html`, `text/css`, `application/javascript`, `image/*`, fonts).
- Serves Doxygen documentation files directly from `backend/doxygen/generated_docs/html` when requesting `/doxygen/*` or `/docs/doxygen/*`.
- Contains an SPA fallback to `frontend/build/index.html` for client-side routed paths, while cleanly returning `404 Not Found` JSON for unrecognized `/api/` paths.
- **Memory Optimization & Reclamation**:
  - Buffer constant `C_BUFF_SIZE` set to 4 MiB (`4 * 1024 * 1024`), down from 64 MiB, drastically reducing per-connection memory allocation.
  - Active heap compaction using `malloc_trim(0)` on connection close (`TASK_CONN_CLOSE`), ensuring freed connection buffers are returned to the OS.
  - Periodic heap trimming every 30 seconds in `server_monitoring_thrd`.
  - True Resident Set Size (RSS) monitoring using `get_current_rss_kb()` via `/proc/self/statm` (fixing the false retention reporting caused by Linux `ru_maxrss`).

### 5.2 REST API Dispatcher (`schoolmoney_srv.c`)
- Registers endpoints matching paths or wildcard route patterns (e.g. `/api/v1/collections/*`).
- Extracts path parameters (e.g., `/api/v1/classes/{class_id}/children/{child_id}/approve`).
- Serves documentation payloads:
  - `/api/v1/specification` (and `/api/specification`) — OpenAPI 3.0 JSON specification.
  - `/api/v1/database` (and `/api/database`) — DB Designer database schema JSON.
  - `/api/v1/documentation` (and `/api/documentation`) — System documentation Markdown.
- Enforces session cookie verification (`session_id`) and role authorization.
- `resolve_non_admin()` rejects administrators with `403` on wallet, class, collection and report endpoints (the administrator only manages accounts).
- Serializes responses via `libcJSON`.

### 5.3 Data-Access Layer (`db_api.c`)
- Encapsulates every SQL query using prepared parameter binding (`PQexecParams`), preventing SQL injection.
- Manages connection lifecycle and provides granular error classification (`db_api_errno`).
- Generates compliant Polish virtual IBAN identifiers (`PL99...` for user wallets, `PL88...` for collection accounts).

---

## 6. Database Schema & Migrations

### 6.1 PostgreSQL Schema Architecture
The relational database schema is created via versioned SQL migrations in `database/migrations/` (applied in order by `setup/dbsetup.bash`):
- `001_init_schoolmoney.sql` – initial schema.
- `002_optional_class_treasurer.sql` – `classes.treasurer_id` becomes optional (a class may exist without a treasurer).
- `003_parent_managed_classes.sql` – Teams-like model: adds `classes.created_by` (class owner, `ON DELETE SET NULL`, index `idx_classes_created_by`), makes `users.iban` nullable and clears the administrator's bank data (`iban = NULL`, `balance = 0`, `external_iban = ''`), drops `collections.is_blocked` (collections are no longer moderated by the administrator).

Tables:
- **`roles` & `users`**: Authentication, profile info, password hashes, virtual IBAN (NULL for administrators), virtual balance, account suspension flag (`is_blocked`).
- **`sessions`**: Secure opaque tokens with expiration timestamps.
- **`classes`**: Classes created by a parent (`created_by` – owner) with an optional treasurer (`treasurer_id`, appointed by the owner) and a unique access code for student enrollment.
- **`children` & `class_memberships`**: Children associated with a parent, enrolled in classes with states: `pending`, `approved`, `rejected`, `withdrawn`.
- **`collections`**: Goals initiated by the class treasurer, with individual target amounts, dates, dedicated virtual IBAN, sub-account balance, and the `is_closed` flag.
- **`collection_payments`**: Parent payment records linked to specific children, tracking payment state and refundability.
- **`collection_payouts`**: Expense disbursements initiated by treasurers against collection balances.
- **`collection_invoices`**: File/receipt records detailing purchases made with collection funds.
- **`wallet_transactions`**: Double-entry ledger of topups, collection payments, refunds, withdrawals, and external transfer simulations.
- **`chat_messages`**: Class-wide and direct peer-to-peer messaging.

### 6.2 DB Designer Schema Format
The database structure is formally modeled in DB Designer JSON format, structured similarly to OpenAPI definitions:
- **Consolidated Root Schema**: [`database/SchoolMoney_Database_1.0.0.json`](../database/SchoolMoney_Database_1.0.0.json)
- **Modular Directory**: [`database/dbdesigner/`](../database/dbdesigner/)
  - `tables/` – JSON schema per table (`roles.json`, `users.json`, `classes.json`, `children.json`, `collections.json`, etc.) detailing field names, data types, nullability, primary key flags, and comments.
  - `relationships.json` – Foreign key definitions, cardinality, and cascade rules (`ON DELETE CASCADE` / `SET NULL`).
  - `indexes.json` – Explicit B-tree, unique, and composite indexes.
- **API Endpoint**: `GET /api/v1/database` provides real-time access to the JSON schema for client tooling and frontend viewers.

---

## 7. HTTP / REST API Endpoints

### Authentication & Profile
- `POST /api/v1/auth/register` — Create new user account and receive session cookie.
- `POST /api/v1/auth/login` — Sign in and issue `session_id` cookie.
- `POST /api/v1/auth/logout` — Invalidate session and clear cookie.
- `GET, PUT /api/v1/me` — Read and update personal profile and external IBAN (bank fields are empty and ignored for administrators).

### Virtual Wallet & Transfers (not available to administrators – 403)
- `GET /api/v1/wallet` — View current balance, IBAN, and transaction ledger.
- `POST /api/v1/wallet/topup` — Simulate instant account topup.
- `POST /api/v1/wallet/external-transfer` — Simulate transfer out to an external bank IBAN.

### Children & Class Enrollment
- `GET, POST /api/v1/children` — List user's children or register a new child.
- `GET, PUT, DELETE /api/v1/children/{id}` — Manage child record.
- `POST /api/v1/children/{id}/join-class` — Enroll child into a class using access code.

### Classes (Owner, Treasurer & Members; not available to administrators – 403)
- `GET /api/v1/classes` — List classes the user owns, treasures or has an approved child in.
- `POST /api/v1/classes` — Any parent creates a class and becomes its owner; `become_treasurer` (default `true`) makes the creator the treasurer right away.
- `GET, PUT /api/v1/classes/{id}` — Class details (members) and modification (owner or treasurer).
- `POST /api/v1/classes/{id}/treasurer` — **Owner only**: appoint or change the treasurer (`{ "user_id": ... }` – the owner or a parent of an approved child). Open collections are transferred to the new treasurer.
- `GET /api/v1/classes/{id}/children` — List children in class with membership status.
- `POST /api/v1/classes/{id}/children/{child_id}/approve` — Approve pending enrollment (owner or treasurer).
- `POST /api/v1/classes/{id}/children/{child_id}/reject` — Reject student enrollment (owner or treasurer).
- `DELETE /api/v1/classes/{id}/children/{child_id}` — Remove child from class (owner, treasurer or the child's parent).

### Collections & Financial Settlements (not available to administrators – 403)
- `GET, POST /api/v1/collections` — List collections (with filters) or create a new collection.
- `GET, PUT /api/v1/collections/{id}` — Collection details.
- `POST /api/v1/collections/{id}/pay` — Parent pays fee for child from wallet balance.
- `POST /api/v1/collections/{id}/refund` — Refund payment before collection closes.
- `POST /api/v1/collections/{id}/payout` — Treasurer withdraws funds to buy supplies/tickets.
- `POST /api/v1/collections/{id}/deposit` — Treasurer returns unused change to collection.
- `POST /api/v1/collections/{id}/close` — Treasurer closes collection and refunds excess funds.
- `GET /api/v1/collections/{id}/audit` — Public transparent ledger of payments & payouts.
- `GET, POST /api/v1/collections/{id}/invoices` — List or upload expense invoices/receipts.

### Reporting & Audits (not available to administrators – 403)
- `GET /api/v1/reports/collection/{id}` — Financial report for a specific collection.
- `GET /api/v1/reports/child/{id}` — Statement of collections and fees for a child.
- `GET /api/v1/reports/class/{id}` — Class ledger report.

### Chat & Messaging
- `GET, POST /api/v1/chat/classes/{id}` — Class chatroom messages.
- `GET /api/v1/chat/direct` — List direct conversation threads.
- `GET, POST /api/v1/chat/direct/{user_id}` — Direct messages between users.
- `GET /api/v1/chat/contacts` — Searchable contact list for new conversations: treasurers, owners and parents of the user's classes (the relation contains the children's names, so a parent can be found by a child's name) and administrators; the administrator sees all users.

### Administration (account administration only)
- `GET /api/v1/admin/users` — List all registered users (no bank data, no class information).
- `POST /api/v1/admin/users/{id}/toggle-block` — Suspend or activate user account.

The former administrative endpoints `/api/v1/admin/treasurers`, `/api/v1/admin/collections`, `/api/v1/admin/collections/{id}/toggle-block`, `/api/v1/admin/classes`, `/api/v1/admin/classes/{id}/treasurer` and `/api/v1/reports/admin` have been **removed**.

### Documentation & Schema Endpoints
- `GET /api/v1/specification` (or `/api/specification`) — Modular OpenAPI 3.0 specification JSON.
- `GET /api/v1/database` (or `/api/database`) — DB Designer database schema JSON.
- `GET /api/v1/documentation` (or `/api/documentation`) — System documentation Markdown content (`{ "markdown": "..." }`).
- `GET /doxygen/*` — Static asset serving of generated Doxygen HTML documentation.

---

## 8. Frontend Single Page Application

Built with **Svelte 5** (Runes architecture: `$state`, `$derived`, `$effect`, `$props`) and **TailwindCSS v4**:
- **`AuthView.svelte`**: Login and registration with demo account chips for instant one-click testing. Polished, natural Polish terminology throughout.
- **`DashboardView.svelte`**: Overview of active collections, children, recent transactions, and quick action shortcuts.
- **`ChildrenView.svelte`**: Child CRUD cards and access code dialog.
- **`ClassesView.svelte`**: "Załóż klasę" dialog (with the *Zostanę skarbnikiem* option), class list with Założyciel/Skarbnik badges, access code sharing, treasurer appointment dialog with search (owner only) and the student approval/rejection panel.
- **`CollectionsView.svelte`**: Visual collection cards, progress bars, payment dialog, payout modal, invoice manager, and audit log.
- **`WalletView.svelte`**: Virtual card display with IBAN, instant topup, external transfer, and ledger history.
- **`ReportsView.svelte`**: Detailed financial reports with print/PDF preview styles.
- **`ChatView.svelte`**: Two-pane messenger supporting class channels and direct peer messages. New private conversations are started from a **search box** (name, e-mail, class or child name) instead of a drop-down list.
- **`AdminView.svelte`**: Account administration only – user search, status filter, block/unblock and a shortcut to a private message. The administrator's navigation contains only *Użytkownicy* and *Wiadomości* (no Zbiórki, Raporty, Klasy, Portfel or statistics).
- **`ConfirmDialog.svelte`**: Application-styled confirmation popup (`confirmDialog()` in `lib/state/dialog.svelte.ts`) used instead of the browser's native `confirm()` (e.g. refund / withdrawal of a payment, closing a collection, deleting a child).

### Live updates (`lib/state/sync.svelte.ts`)
Changes appear without reloading the page: after every mutation the views call `sync.notify()`, which refreshes the user profile, class membership (roles such as treasurer) and all mounted views (`onSync()` hook). Additionally data is refreshed every 15 seconds and whenever the browser tab regains focus, so actions of other users (e.g. a new treasurer appointment, approved enrolment, new payment) show up automatically.

### Layout
Navigation items, badges, buttons and table cells use `whitespace-nowrap` / `truncate` (with a `title` tooltip) so longer texts stay on a single line instead of wrapping.

### Documentation Views (`components/documentation/`)
The documentation is **not** a tab of signed-in users. It is reachable only from the sign-in screen (before login / after logout) via the *Dokumentacja* link.

- **`DocumentationView.svelte` (`/documentation`)**: The primary documentation hub displaying 3 feature tiles (OAS, Doxygen, DB Schema) and rendering `DOCUMENTATION.md` parsed via `marked` directly within the UI.
- **`DocumentationDatabaseView.svelte` (`/documentation/database`)**: Dedicated database schema explorer parsing the DB Designer schema. Allows selecting tables, browsing column definitions, types, nullability, keys, foreign relationships, indexes, and copying/downloading raw JSON.
- **`DocumentationApiView.svelte` (`/documentation/API`)**: Interactive C23 Doxygen code documentation viewer with an embedded fullscreen iframe and architecture overview.
- **`DocumentationOasView.svelte` (`/documentation/specification`)**: OpenAPI specification viewer with interactive endpoint explorer, schemas, and direct raw JSON download.

---

## 9. Authentication & Security
- Sessions are stored in the database with high-entropy tokens and expiration timestamps.
- Tokens are delivered exclusively through `Set-Cookie: session_id=...; HttpOnly; SameSite=Lax`.
- All database queries use parameterized placeholders (`$1`, `$2`), eliminating SQL injection risks.
- Passwords in demo seeds use bcrypt (`crypt(..., gen_salt('bf', 8))`).
- Role-based access control prevents parents from accessing treasurer/owner actions, non-admins from hitting administrative endpoints, and administrators from accessing classes, collections, reports and wallets.

---

## 10. Local Development, Tasks & Operations

### Operating System Support
`bootstrap.bash` is strictly optimized for **Arch Linux** using native `pacman` packages. All legacy Debian/Ubuntu package manager branches have been removed to ensure a clean, modern C23 / `io_uring` environment without fragmentation.

### Common Development Tasks
All operations are executed through the `setup/` scripts or the pre-configured VS Code tasks:
- **Configure & Build**: `CMake Build Backend` & `Bun Build Frontend`.
- **Doxygen Generation**: `doxygen backend/doxygen/Doxyfile` (automatically invoked during bootstrap).
- **Database Operations**: `./setup/dbsetup.bash`, `./setup/dbreset.bash`, `./setup/clear_data.bash`.
- **Run Application**: `./setup/run_local.bash`.
- **OpenAPI bundle**: `bun x @apidevtools/swagger-cli bundle api/SchoolMoney_API_1.0.0.json --outfile api/SchoolMoney_API_1.0.0_onefile.json --type json` (VS Code task *Api Generate Specs*).

### PDF exports
The root directory contains PDF exports of the documentation: `SchoolMoney_Documentation.pdf` (this document), `SchoolMoney_API_Endpoints.pdf` (OpenAPI endpoints) and `SchoolMoney_Database_Schema.pdf` (database schema).
