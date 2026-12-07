# SeatWise — Verification & Benchmark Report

**Date:** 2026-12-07  
**Environment:** Windows 11 host (`node v22.11.0`, `npm 10.9.0`) + WSL2 Ubuntu 24.04 (`g++ 13.3.0`, `cmake 3.28`, `ninja`)  
**Policy:** Zero fabricated numbers; only directly observed command outputs are reported as passing.

---

## 1. Executed & Passing Checks

### 1.1 C++20 Compilation & GoogleTest Suites (`-std=c++20 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`)
Executed via `ctest` in WSL Ubuntu across three CMake build targets:

| Suite | Build Target | Tests Passed | Total Time | Covered Scope |
| :--- | :--- | :---: | :---: | :--- |
| **Domain, Auth, Concurrency & Saga** | `~/seatwise_auth_build` | **17 / 17** | `1.23 s` | PBKDF2 password hashing, HS256 JWT issuance/tamper/expiry, RBAC policy, refresh token rotation, value objects, Booking State Pattern, Pricing Strategies, Seat Hold & Expiry, Workflow Facade, **1,000-thread single-seat stress test**, multi-seat rollback, Payment Gateway Factory/Adapters, Saga idempotency/compensation/reconciliation, webhook deduplication. |
| **Messaging, Outbox & Failure Injection** | `~/seatwise_msg_build` | **7 / 7** | `0.03 s` | Outbox survival across Kafka outage & broker restart, DLQ routing, Notification & Analytics deduplication, consumer retries & poison-pill DLQ, PostgreSQL downtime recovery, Notification worker crash recovery, CircuitBreaker network timeout recovery. |
| **Observability & Security** | `~/seatwise_obs_build` | **4 / 4** | `0.04 s` | Sensitive data masking in structured JSON logs + W3C `traceparent`, Prometheus `/metrics` exposition, CircuitBreaker `Closed -> Open -> HalfOpen -> Closed`, UUID input validation. |
| **Total C++20 Automated Tests** | — | **28 / 28 (100%)** | `1.30 s` | **0 warnings, 0 failures** |

#### Observed 1,000-Thread Concurrency Stress Metrics (`ConcurrencyStressTest.ThousandThreadsCompeteForSameSeatExactlyOneWins`, in-process `ThreadSafeSeatStore`)
- **Concurrent Threads:** `1,000` (released simultaneously via `std::latch`)
- **Successes:** `1`
- **Conflicts:** `999`
- **Errors:** `0`
- **Elapsed Time:** `135.77 ms`
- **Observed Throughput:** `7,365.4 req/sec`

---

### 1.2 Frontend Checks (`apps/frontend/`)
| Check | Command | Outcome | Observed Details |
| :--- | :--- | :---: | :--- |
| **TypeScript Typecheck** | `npm run typecheck` (`tsc --noEmit`) | **Passed** | 0 type errors |
| **ESLint** | `npm run lint` (`eslint .`) | **Passed** | 0 lint errors |
| **Vitest Component Tests** | `npm test` (`vitest run`) | **Passed (1 / 1)** | `SeatMap.test.tsx`: verified available seat selection & disabled held/booked seats (`5.27 s` total, `400 ms` test) |
| **Vite Production Build** | `npm run build` | **Passed** | 54 modules transformed, `dist/` bundle built in `2.37 s` |

---

## 2. Suites Created But Not Executed Locally (Environment Blockers)

The following suites are implemented and ready to run, but **could not be executed** in this environment because `docker`, `postgresql`, `redis`, `kafka`, `drogon`, `libpq-dev`, `k6`, and Playwright browser binaries are not installed on the host:

1. **Full Drogon Backend Binary & Live PostgreSQL/Redis/Kafka Integration Tests:**
   - Implemented in `apps/backend/`, `services/*`, and [pg_concurrency_test.cpp](file:///d:/SeatWise/tests/integration/pg_concurrency_test.cpp).
   - **Run in Docker:**
     ```bash
     cp .env.example .env
     docker compose -f infrastructure/docker/docker-compose.microservices.yml --env-file .env up --build -d
     ```
2. **k6 Load & Latency Benchmark Suite ([seatwise-load.js](file:///d:/SeatWise/tests/load/seatwise-load.js)):**
   - Configured with `smoke`, `stress`, and `spike` profiles measuring `rps`, `avg`, `p95`, `p99`, and error rates.
   - **Run against live gateway:**
     ```bash
     k6 run -e LOAD_PROFILE=stress tests/load/seatwise-load.js
     ```
3. **Playwright Browser E2E Suite ([seatwise.spec.ts](file:///d:/SeatWise/tests/e2e/seatwise.spec.ts)):**
   - Covers end-to-end customer registration, event discovery, seat map hold, checkout, payment confirmation, and organizer workspace.
   - **Run against live stack:**
     ```bash
     npx playwright test --config=tests/e2e/playwright.config.ts
     ```
