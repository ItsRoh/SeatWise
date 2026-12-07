# AGENTS.md — SeatWise Engineering Constitution & Permanent Rules

This document defines the **permanent engineering standards, architectural constraints, and agent workflow rules** for the **SeatWise** repository. Every contributor and AI coding agent must follow these rules without exception.

Keep this document updated as architectural decisions evolve (see [ARCHITECTURE_DECISIONS.md](docs/ARCHITECTURE_DECISIONS.md)).

---

## 1. General Development Rules

- **SOLID & Clean Architecture:** Follow SOLID principles, Clean Architecture, and Dependency Inversion. Maintain strict separation between **Domain**, **Application**, **Infrastructure**, and **Presentation** layers.
- **Composition Over Inheritance:** Prefer composition and small focused interfaces over deep class hierarchies. Avoid unnecessary abstractions, speculative generality, and over-engineered design patterns.
- **Code Clarity & Structure:** Use meaningful, domain-accurate names. Avoid giant functions and god classes; keep functions single-purpose with shallow nesting and early returns.
- **No Duplication:** Never duplicate business logic across modules or handlers. Extract shared domain rules or helpers into the appropriate layer.
- **Security & Secrets:** Never introduce hardcoded credentials, API keys, JWT secrets, HMAC keys, or passwords in source code, tests, or Dockerfiles. Always load secrets via environment variables or secret mounts.
- **Time & Money:**
  - Always use **UTC** (`TIMESTAMPTZ` in PostgreSQL, ISO-8601 `Z` in APIs) for all timestamps. Never rely on local server timezone or application clocks for reservation expiration—use PostgreSQL `NOW()`.
  - Store monetary values as integer minor units (`int64_t` / `BIGINT`) paired with an ISO-4217 currency code. Never use floating-point types for money.
- **Explicit Error Handling:** Handle all errors and exceptions explicitly. Never silently swallow errors or ignore return codes.
- **Resource & State Discipline:** Use RAII for all resources (DB transactions, sockets, file handles, locks). Never use global mutable state. Avoid the Singleton pattern as a default solution—prefer explicit dependency injection.

---

## 2. C++20 Engineering Rules

- **Standard & STL:** Target **C++20** (`CMAKE_CXX_STANDARD 20`, `CMAKE_CXX_STANDARD_REQUIRED ON`). Use modern STL (`std::ranges`, `std::span`, `std::string_view`, `std::optional`, `std::variant`, `std::chrono`).
- **Ownership & Memory Safety:**
  - Avoid raw owning pointers (`new`/`delete`). Use `std::unique_ptr` for exclusive ownership and `std::shared_ptr` only when shared lifetime is genuinely required (e.g., async Drogon callbacks).
  - Prefer **value semantics** and **move semantics** where appropriate.
- **Const Correctness:** Mark methods, parameters, and local variables `const` wherever mutation is not intended.
- **Error & Exception Hygiene:** Use explicit result types (e.g., `Result<T, DomainError>`) for expected domain/business failures and reserve exceptions for truly exceptional/unrecoverable boundary failures. Catch exceptions explicitly at service/controller boundaries.
- **Compiler Warnings & Formatting:**
  - Compile with strong warnings enabled:
    - GCC/Clang: `-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror` (or project-configured warning-as-error policy).
    - MSVC: `/W4 /permissive-`.
  - **Do not suppress compiler warnings** (`#pragma warning(disable:...)` or `-Wno-...`) without a documented justification in code.
  - Follow consistent formatting (`.clang-format` based on project style).

---

## 3. Database Rules (PostgreSQL)

- **Parameterized Queries Only:** All database operations must use parameterized queries or safe ORM bindings. Never construct SQL queries via string concatenation or interpolation with user input.
- **ACID Transactions:** Use explicit transactions (`PgTransactionScope` with RAII rollback) for every operation requiring atomicity (e.g., seat locking + outbox write, booking confirmation + ticket generation).
- **Schema Integrity & Constraints:** Implement appropriate primary keys, foreign keys, `CHECK` constraints, `UNIQUE` constraints, and partial indexes. Never trust application-level validation alone for uniqueness, state invariants, or concurrency guarantees.
- **Canonical Lock Ordering:** When locking multiple rows (e.g., `show_seats`), always sort identifiers in ascending order before executing `SELECT ... FOR UPDATE` to prevent deadlocks.
- **Version-Controlled Migrations:** All schema changes must be delivered as immutable, version-controlled SQL migration files. Never modify applied migrations in place.
- **No Silent DB Failures:** Never silently discard database errors, affected row counts, or constraint violations.
- **Strict Schema Boundaries:** Each domain/service owns its own PostgreSQL schema (`auth`, `catalog`, `inventory`, `booking`, `payment`, `notification`). Cross-domain SQL joins are forbidden.

---

## 4. Distributed Systems & Concurrency Rules

- **Source of Truth:** **PostgreSQL** is the sole authoritative source of truth for seat ownership, booking state, and payment state. **Never** use Redis as the sole guarantee against double booking.
- **Idempotency Everywhere:**
  - All retryable mutating APIs (`POST /bookings/reserve`, `POST /bookings/{id}/pay`, `POST /bookings/{id}/cancel`) must enforce `Idempotency-Key` validation backed by PostgreSQL.
  - All payment webhooks must be deduplicated by `provider_event_id`.
- **Timeouts & Retries:** Every external HTTP/gRPC/DB/Kafka call must have explicit timeouts and bounded retry policies with jittered exponential backoff (only for transient errors). Protect inter-service gRPC calls with circuit breakers.
- **Transactional Outbox & At-Least-Once Delivery:**
  - Never perform dual writes (DB commit + direct Kafka publish). Always write domain events to `outbox_events` within the same PostgreSQL transaction.
  - **Do not claim exactly-once delivery** when implementing at-least-once delivery. Design every Kafka event consumer to be **idempotent** (tracked via `processed_events`).
- **Explicit Service Contracts:** Define strict C++ interface boundaries (`IInventoryGateway`, `IPaymentGateway`) and versioned `.proto` / JSON event schemas. Communicate across domain boundaries only through these contracts.

---

## 5. Testing Rules

- **Comprehensive Test Pyramid:**
  - **Unit Tests (GoogleTest):** Every important business rule, state machine transition, price calculation, idempotency check, and canonical lock-sorting helper must have unit tests.
  - **Database Integration Tests:** Verify real PostgreSQL transactions, constraints, migrations, outbox persistence, and expiration sweeper behavior against a real PostgreSQL instance.
  - **Concurrency Tests:** Multi-threaded stress tests must verify that concurrent seat reservation attempts on overlapping seats produce **zero double bookings** and **zero unhandled deadlocks**.
  - **API Tests:** Verify REST endpoints, auth/RBAC enforcement, validation, idempotency headers, and error envelopes.
  - **End-to-End Tests:** Verify critical user flows (Register → Browse → Reserve → Pay/Webhook → Ticket → Cancel/Refund → Waitlist).
- **Test Integrity:** **Never** weaken assertions, skip failing cases, or delete tests just to make the test suite pass.
- **Continuous Verification:** Run relevant builds and tests after every significant change before concluding a task.

---

## 6. Agent Workflow Rules

For **every** task in this repository, agents must follow this sequence:

1. **Inspect:** Read relevant files and check the current repository state.
2. **Understand:** Review existing architecture docs (`docs/`) and domain boundaries.
3. **Plan:** Prepare a clear implementation plan before making edits.
4. **Implement:** Implement **only** the required functionality—avoid unrelated refactors or scope creep.
5. **Build & Test:** Compile the project and run unit, integration, and relevant tests.
6. **Fix:** Resolve all compiler warnings, test failures, and runtime errors.
7. **Review:** Inspect changed files for regressions, boundary violations, or security issues.
8. **Document:** Update `docs/` and `AGENTS.md` whenever APIs, schemas, or architectural decisions change.

### Completeness & Honesty Policy
- **No Placeholders:** Do not leave stubbed placeholder functions, fake hardcoded implementations (outside explicitly designated mock gateways), or unfinished `TODO`s in completed functionality.
- **Explicit Limitations:** When a feature or verification step cannot be completed (e.g., missing dependency or environment constraint), state the exact limitation explicitly rather than claiming it is complete.
