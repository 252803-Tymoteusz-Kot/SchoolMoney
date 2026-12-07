# SchoolMoney - School Collection & Class Funds Management Platform

**SchoolMoney** is a fullstack web application designed for transparent, secure, and hassle-free management of school fees, class trips, events, and sub-account collections. It works like **Teams + collections**: any parent can create a class, become its owner and appoint the class treasurer (themself or another parent of the class), who then runs collections. The platform administrator only manages user accounts.

---

## 1. System Architecture & Tech Stack

- **Backend (C23)**:
  - High-performance asynchronous HTTP/1.1 and HTTPS server built in **C23** utilizing Linux kernel **`io_uring`**.
  - TLS 1.3 encryption with **OpenSSL**.
  - Direct connection pooling and queries to **PostgreSQL** via **`libpq`**.
  - **`libcJSON`** for high-speed JSON serialization and deserialization.
  - RESTful architecture with cookie-based session authentication (`HttpOnly`, `SameSite=Lax`).
  - Automated 308 HTTP-to-HTTPS redirect thread.
  - Native Single Page Application (SPA) static file serving with cache-control headers.

- **Frontend (Svelte 5 & TailwindCSS)**:
  - Modern reactive Single Page Application (SPA) powered by **Svelte 5** and **Runes** (`$state`, `$derived`, `$effect`, `$props`).
  - **TailwindCSS v4** — light, card-based UI (white cards, slate typography, indigo accent) following the SchoolMoney design mockup.
  - **Bun** package manager and **Vite** bundler for sub-second build times.
  - Modular API client with complete TypeScript type safety.

- **Database (PostgreSQL & DB Designer)**:
  - Comprehensive schema supporting roles, users, sessions, classes, children, class memberships with approval workflow, collections, partial payments, treasurer payouts, invoice receipts, virtual wallets, transaction logs, and class/direct chat.
  - Formally specified in DB Designer JSON format ([`database/SchoolMoney_Database_1.0.0.json`](database/SchoolMoney_Database_1.0.0.json) and modular [`database/dbdesigner/`](database/dbdesigner/)).
  - Initialized with realistic sample seed data for immediate testing and presentation.

- **OpenAPI 3.0 & Interactive Documentation**:
  - Modular JSON OpenAPI specification under `api/oas/paths/path/` with root bundle `api/SchoolMoney_API_1.0.0.json`.
  - Comprehensive Documentation Hub integrated into the frontend (`/documentation`) with dedicated subpages for DB Schema (`/documentation/database`), Doxygen Code Docs (`/documentation/API`), and OpenAPI Specification (`/documentation/specification`).
  - Native endpoints: `/api/v1/specification`, `/api/v1/database`, `/api/v1/documentation`, and `/doxygen/*`.

- **High-Performance Memory Management**:
  - Compact per-connection buffers (4 MiB) preventing memory spikes.
  - Explicit heap trimming via `malloc_trim(0)` upon socket closure and during idle monitoring.
  - Accurate live Resident Set Size (RSS) telemetry via `/proc/self/statm`.

- **Local Execution**:
  - The application is entirely local. All VPS/SSH/certbot deployment dependencies have been removed.
  - Includes automated local database scripts (`setup/`) and dedicated Arch Linux environment bootstrap.

---

## 2. Requirements & Prerequisites

### Runtime Prerequisites
- Linux Kernel >= 5.10 (with `io_uring` support enabled)
- **Arch Linux** (the sole supported distribution for automated native bootstrapping via `bootstrap.bash`)
- PostgreSQL >= 15
- OpenSSL >= 3.0

### Build Prerequisites
- GCC >= 14 (with `-std=c23` support)
- CMake >= 3.25 (Ninja recommended and installed via `pacman`)
- Bun >= 1.2 (`curl -fsSL https://bun.sh/install | bash`)
- Arch Linux native libraries: `postgresql-libs`, `cjson`, `openssl`, `liburing`, `doxygen`, `graphviz`

*(Note: `bootstrap.bash` is strictly tailored for **Arch Linux** using `pacman`. All legacy Debian/Ubuntu package manager configurations have been removed to guarantee clean, deterministic builds on rolling Arch packages.)*

---

## 3. Quick Start Guide

### Step 1: Automatic Bootstrap
Run the self-contained bootstrap script to install system packages, setup the database, build the frontend, and compile the backend:
```bash
./bootstrap.bash
```

### Step 2: Database Management Scripts
The `setup/` directory contains convenient scripts for local database operations:

- **Setup & Seed Database** (applies migrations and loads demo data):
  ```bash
  ./setup/dbsetup.bash
  ```

- **Reset Database** (drops all tables, re-applies migrations and seeds):
  ```bash
  ./setup/dbreset.bash
  ```

- **Clear Data** (truncates all tables and re-seeds default roles):
  ```bash
  ./setup/clear_data.bash
  ```

Connection parameters can be overridden via environment variables (`DB_HOST`, `DB_PORT`, `DB_NAME`, `DB_USER`, `DB_PASSWORD`). Default values match local PostgreSQL defaults:
- Database: `schoolmoney`
- User: `schoolmoney_user`
- Password: `1234`
- Host/Port: `localhost:5432`

### Step 3: Run SchoolMoney Locally
To launch the server:
```bash
./setup/run_local.bash
```
Or with custom ports:
```bash
SCHOOLMONEY_SERVER_PORT=8443 SCHOOLMONEY_HTTP_REDIRECT_PORT=8080 ./setup/run_local.bash
```

Open your browser and navigate to:
- **HTTPS Application**: [https://localhost:8443](https://localhost:8443)
- **HTTP Redirect**: [http://localhost:8080](http://localhost:8080) (redirects to HTTPS)
*(On first start `setup/gen_cert.bash` generates a self-signed certificate for `localhost` into `backend/.certificates/` (git-ignored) — accept it in the browser.)*

For frontend work with hot reload, run the backend and then the Vite dev server (it proxies `/api` to `https://localhost:8443`):
```bash
cd frontend && bun run dev   # http://localhost:5173
```

### Running on Windows (WSL2)
The backend uses `io_uring`, so on Windows it runs inside WSL2 (e.g. Ubuntu). Install the dependencies there once
(Debian/Ubuntu equivalents of the Arch packages), then use the same scripts from the WSL shell:
```bash
sudo apt-get install -y build-essential cmake ninja-build pkg-config libssl-dev libcjson-dev libpq-dev liburing-dev postgresql openssl
sudo service postgresql start
sudo -u postgres psql -c "CREATE USER schoolmoney_user WITH PASSWORD '1234' CREATEDB"
sudo -u postgres createdb -O schoolmoney_user schoolmoney
curl -fsSL https://bun.sh/install | bash
./setup/dbsetup.bash && (cd frontend && bun install && bun run build)
cmake -S backend/cmake -B backend/cmake/build -G Ninja && cmake --build backend/cmake/build
./setup/run_local.bash
```
WSL2 forwards `localhost` ports, so the app is reachable from the Windows browser at https://localhost:8443.

### Step 4: Reset the System to the Initial State (Arch Linux)
`setup/reset_system.bash` undoes `bootstrap.bash` using `pacman`:
```bash
./setup/reset_system.bash --dry-run   # show the plan, change nothing
./setup/reset_system.bash             # asks for confirmation; --yes skips it
```
It drops the `schoolmoney` database and role, stops/disables PostgreSQL (its data directory is deleted only when it
contains no other databases), removes libjwt (AUR package or the `/usr/local` source build), uninstalls the packages
listed in `bootstrap.bash` with `pacman -Rns`, removes Bun (`~/.bun` and its `PATH` lines) and the project build artifacts
(`--keep-project-files` skips the last step). The package list is read from `bootstrap.bash`, so both stay in sync.
Packages that are part of a normal Arch installation (`base-devel`, `openssl`, `curl`, `git`, `tar`, `gzip`,
`ca-certificates`) and packages still required by other software are never removed. The `pacman -Syu` system
upgrade performed by the bootstrap cannot be undone.

---

## 4. Preconfigured Demo Accounts

The seed (`database/seeds/seed.sql`) includes ready-to-use accounts for all roles. The login screen has one-click
buttons for *Rodzic*, *Skarbnik* and *Admin*, or sign in manually:

| Role | Email | Password | Details |
|---|---|---|---|
| **Administrator** | `admin@schoolmoney.local` | `admin123` | Paweł Adamczyk – account administration only (search, block / unblock users) and support messages; no classes, collections, reports or bank account |
| **Treasurer (Klasa 3A, SP nr 12)** | `anna.kowalska@schoolmoney.local` | `password123` | Owner and treasurer of 3A; access code `KLASA3A2026`; trip to Toruń, class fund, closed theatre collection; mother of Alicja |
| **Treasurer (Klasa 1B, V LO)** | `tomasz.zielinski@schoolmoney.local` | `password123` | Owner and treasurer of 1B; access code `LICEUM1B`; trip to Gdańsk (instalments, one withdrawn payment); father of Oliwia |
| **Parent** | `jan.nowak@schoolmoney.local` | `password123` | Jakub (3A) and Maja (1B, Gdańsk paid in instalments) |
| **Parent** | `magdalena.wisniewska@schoolmoney.local` | `password123` | Twins: Filip (3A, paid in 2 instalments) and Zofia (3A, waiting for approval) |
| **Parent** | `piotr.kaminski@schoolmoney.local` | `password123` | Szymon (3A) |
| **Parent** | `karolina.lewandowska@schoolmoney.local` | `password123` | Hanna (3A) and Kacper (1B) |
| **Parents** | `michal.wojcik@…`, `agnieszka.mazur@…`, `krzysztof.dabrowski@…`, `ewelina.krol@…` (`schoolmoney.local`) | `password123` | Lena, Antoni (3A); Julia, Wiktor (1B) |

The data covers the school year 2026/2027 (3rd grade → born 2017, 1st grade of liceum → born 2011). Passwords are stored as
bcrypt hashes (`pgcrypto`), IBANs are valid Polish NRB numbers, every wallet balance equals the sum of its transactions,
every collection balance equals payments minus payouts, and every payout has a matching invoice.

---

## 5. VS Code Tasks (`.vscode/tasks.json`)

Only the tasks needed in day-to-day development are visible in **Terminal -> Run Task...**; the remaining
building blocks are hidden (`"hide": true`) and run as dependencies.

| Visible task | What it does |
|---|---|
| **`INITIAL CONFIGURATION (CLICK ME!)`** | One-time setup: bootstrap, DB setup + seed, TLS cert, CMake configure, `bun install`, frontend build, OpenAPI bundle. |
| **`Run Locally`** (`Ctrl+Shift+B`) | Configures + compiles the backend, builds the frontend and starts `schoolmoney_app` (does **not** reset data). |
| **`Frontend Dev Server (HMR)`** | `bun run dev` on http://localhost:5173 with `/api` proxied to the running backend. |
| **`Database Reset (Local)`** | `./setup/dbreset.bash` — drops schema, re-applies migrations and the demo seed. |
| **`CLEAN WHOLE PROJECT`** | Removes backend build, binary, docs output, `node_modules` and frontend build. |
| **`RESET SYSTEM (uninstall bootstrap, pacman)`** | Runs `./setup/reset_system.bash` — undoes `bootstrap.bash` (see below). Asks for confirmation. |

Hidden helpers: `bootstrap project`, `Database Setup (Local)`, `Database Clear Data (Local)`, `Generate TLS Certificate`,
`CMake Configure/Build/Clean Backend`, `reconfigure schoolmoney_app` (used by the debugger launch config),
`Bun Install/Build/Clean Frontend`, `Docs Generate/Clean Backend`, `Api Generate Specs`, `run schoolmoney_app`,
`Restart Clangd/Svelte LSP`.

---

## 6. Functional Capabilities

- **User Accounts & Authentication**:
  - Registration, login, `HttpOnly` + `Secure` session cookie `schoolmoney_session` (random 192-bit token), profile management (`/api/v1/me`) with a predefined avatar list.
  - A new account belongs to no class: the dashboard offers "Dołącz do klasy" (child + access code); class-only tabs show a notice until the treasurer approves the child.
  - A new user can also create their own class right away ("Załóż klasę").
  - Roles: Parent (`parent`), Treasurer (`treasurer`, granted automatically while the user treasures a class), Platform Admin (`admin`). Class ownership is stored per class (`classes.created_by`).
- **Virtual Wallet & Payments (Simulated)**:
  - Every parent receives a virtual IBAN (`PL99...`) and virtual balance. The administrator has no virtual or real bank account (wallet endpoints return 403).
  - Simulated instant topup (`/api/v1/wallet/topup`).
  - Outgoing external transfer simulation (`/api/v1/wallet/external-transfer`).
- **Children Management**:
  - Parents register children with birth date and an avatar picked from a predefined list.
  - Children join classes using class access codes (`/api/v1/children/{id}/join-class`).
- **Class Management**:
  - Any parent creates a class (`POST /api/v1/classes`) and becomes its owner; with *Zostanę skarbnikiem* (`become_treasurer`) they are also the treasurer.
  - The owner appoints or changes the treasurer – themself or a parent of an approved child (`POST /api/v1/classes/{id}/treasurer`); open collections move to the new treasurer. The administrator cannot appoint treasurers.
  - Student enrollment workflow: `pending` -> `approved` or `rejected` (decided by the owner or the treasurer).
- **Collections (Zbiórki)**:
  - Treasurers initiate collections with per-child amounts, descriptions and deadlines; the logo is generated automatically from the title.
  - A parent pays only for their own child enrolled in the class (instalments allowed, no overpayment); administrators have no access to collections.
  - Parents can request refunds before the collection closes; the confirmation is an in-app dialog (no native browser popup).
  - Treasurers make expense payouts for collection goals and return unused funds (`deposit back`).
  - Every payout automatically creates an invoice/receipt (printable PDF) visible to all class parents; there is no manual upload.
  - A parent can withdraw a payment while the collection is open; if the treasurer already paid part of the money out, only what is left on the sub-account is returned.
  - Closing a collection returns the remaining balance to the parents; afterwards no payouts or deposits are possible.
  - Live audit log displaying all payments, payouts, and current sub-account balance.
- **Reporting & Accounting**:
  - Detailed financial reports for collections, children and classes (no global statistics; administrators have no access to reports).
  - Print-ready and PDF-export layout.
- **Chat & Messaging**:
  - Class-wide chatroom for parents and the class treasurer (members only; administrators have no class chat).
  - Direct private messaging with a **search box** instead of a list (`GET /api/v1/chat/contacts`): parents of the user's classes can be found by name, e-mail, class or their children's names; the administrator can message any user.
- **Administrator Panel**:
  - Account administration only: user search, status filter and one-click account suspension / unblocking (`is_blocked`).
  - No tabs or features for classes, treasurers, collections (Zbiórki), reports (Raporty) or statistics.
- **Live updates**:
  - Views refresh automatically after every change, every 15 s and when the browser tab regains focus – no manual page reload needed.

---

## 7. OpenAPI Specification & DB Designer Database Schema

### OpenAPI 3.0 REST Specification
The API is fully documented according to OpenAPI 3.0 standards:
- Root modular definition: [`api/SchoolMoney_API_1.0.0.json`](api/SchoolMoney_API_1.0.0.json)
- Bundled single-file: [`api/SchoolMoney_API_1.0.0_onefile.json`](api/SchoolMoney_API_1.0.0_onefile.json)
- Live server endpoint: `GET /api/v1/specification` (or `/api/specification`)
- PDF export of all endpoints: [`SchoolMoney_API_Endpoints.pdf`](SchoolMoney_API_Endpoints.pdf)

### DB Designer Relational Schema
The PostgreSQL relational database is structured in DB Designer JSON format (matching the OpenAPI structure):
- Root consolidated schema: [`database/SchoolMoney_Database_1.0.0.json`](database/SchoolMoney_Database_1.0.0.json)
- Modular definitions: [`database/dbdesigner/`](database/dbdesigner/)
  - `tables/` – 13 individual table definitions with column types, nullability, defaults, primary keys and descriptions.
  - `relationships.json` – Foreign key references and cascade actions.
  - `indexes.json` – Unique and performance indexes.
- Live server endpoint: `GET /api/v1/database` (or `/api/database`)
- PDF export: [`SchoolMoney_Database_Schema.pdf`](SchoolMoney_Database_Schema.pdf); full documentation: [`SchoolMoney_Documentation.pdf`](SchoolMoney_Documentation.pdf)

---

## 8. Integrated Documentation Center

The frontend includes an integrated documentation platform with a central landing page and three dedicated subpages. It is available only on the sign-in screen (before login / after logout), not as a tab of a signed-in user:

| Route | View | Description |
|---|---|---|
| **`/documentation`** | Documentation Hub | Landing page featuring 3 interactive tiles (OAS, Doxygen, DB Schema) and parsed Markdown system documentation. |
| **`/documentation/database`** | Database Schema | Interactive DB Designer explorer with table selector, column data types, keys, relationships, indexes, and raw JSON export. |
| **`/documentation/API`** | Doxygen Code Docs | Embedded interactive Doxygen HTML documentation covering all C23 backend structs, functions, and modules. |
| **`/documentation/specification`** | OpenAPI Specification | Interactive OAS 3.0 explorer with endpoint breakdown, schema browser, and JSON download. |

### Backend Documentation Endpoints
- `GET /api/v1/specification` — Returns the OpenAPI 3.0 root JSON specification.
- `GET /api/v1/database` — Returns the DB Designer schema JSON.
- `GET /api/v1/documentation` — Returns the system Markdown documentation as `{ "markdown": "..." }`.
- `GET /doxygen/*` — Serves static Doxygen HTML files and assets generated in `backend/doxygen/generated_docs/html`.

---

## 9. Server Memory Architecture & Monitoring

### Root Cause Analysis of Memory "Retention"
1. **Linux `ru_maxrss` Behavior**: The previous server CLI `status` command read memory usage via `getrusage(RUSAGE_SELF, ...)`. On Linux, `ru_maxrss` is the monotonically non-decreasing high-water mark of Resident Set Size since process start. It **never decreases**, even when all connection memory is completely freed.
2. **glibc Arena Page Retention**: The standard GNU C library allocator (`ptmalloc`) holds freed memory chunks in thread arenas for reuse rather than immediately returning virtual memory pages to the OS kernel via `madvise`/`brk`.
3. **Oversized Session Buffers**: The connection buffer constant `C_BUFF_SIZE` was configured to 64 MiB (`64 * 1024 * 1024`), allocating over 128 MiB of heap memory per active TLS socket session.

### Implemented Optimization & Telemetry
- **Compact Buffer Footprint**: Reduced `C_BUFF_SIZE` to 4 MiB (`4 * 1024 * 1024`), slashing per-session memory footprint by over 90% while maintaining high network throughput.
- **Active Heap Trimming (`malloc_trim`)**: Explicitly invoke `malloc_trim(0)` upon socket teardown (`TASK_CONN_CLOSE`), inside the periodic background monitoring thread (`server_monitoring_thrd`), and during CLI `status` invocations to immediately release unused heap pages back to the kernel.
- **Accurate Live RSS Telemetry**: Implemented `get_current_rss_kb()` reading `/proc/self/statm` to measure genuine instantaneous Resident Set Size in real time.
- **Updated CLI Telemetry**: The server interactive console (`>> status`) now reports both live and peak metrics:
  ```text
  Memory (Current RSS):  24.32 MB (24908 KB)
  Memory (Peak RSS):     38.15 MB (39064 KB)
  ```
