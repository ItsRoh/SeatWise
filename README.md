# SeatWise — Distributed Ticket Booking & Reservation System

**SeatWise** is a production-oriented, full-stack distributed ticketing platform inspired by BookMyShow. Built with **C++20 (Drogon)**, **React + TypeScript + Vite**, **PostgreSQL 16**, **Redis 7**, **Apache Kafka (KRaft)**, and **Nginx**, SeatWise demonstrates **advanced Low-Level Design (LLD)**, **High-Level Design (HLD)**, **deadlock-free concurrency control**, **idempotent payment sagas**, and **event-driven resilience**.

---

## Key Features

- **Zero Double-Booking Concurrency Engine:** Atomic PostgreSQL seat holds (`UPDATE ... WHERE status = 'AVAILABLE' OR expired`) with canonical ascending `seat_id` ordering and `5-minute` TTLs.
- **Distributed Booking Saga:** Orchestrated `CREATED → HELD → PAYMENT_PENDING → CONFIRMED` lifecycle with automatic compensation (`PAYMENT_FAILED` + seat release) and reconciliation for timed-out/uncertain payments.
- **Idempotent APIs & Webhooks:** `Idempotency-Key` enforcement on booking/payment endpoints and `provider_event_id` deduplication on webhooks.
- **Transactional Outbox & Reliable Kafka Consumers:** Zero dual-write hazards via `messaging.outbox_events`, manual offset commits, retries, `messaging.inbox_events` deduplication, and `seatwise.dlq`.
- **RBAC & Security:** PBKDF2-HMAC-SHA256 password hashing (100k iterations), HS256 JWT access tokens, rotating refresh tokens, parameterized SQL, Nginx rate limiting, CORS, and sensitive log masking.
- **Full-Stack Dark Navy UI:** Customer event discovery, interactive seat map (5 visual states + tier colors + live 5-minute countdown), mock UPI/Card checkout, Organizer analytics & layout builder, and Admin monitoring.
- **Observability:** Structured JSON logs with W3C `traceparent` & `X-Request-Id`, Prometheus `/metrics`, OpenTelemetry Collector, and Grafana dashboards.

---

## Technology Stack

| Layer | Technologies |
| :--- | :--- |
| **Backend** | C++20, Drogon, CMake, Ninja, GoogleTest, `nlohmann/json`, `librdkafka++`, `hiredis`, `libpq` |
| **Frontend** | React 18, TypeScript 5, Vite 5, React Router, Vitest, React Testing Library, ESLint |
| **Data & Messaging** | PostgreSQL 16 (Source of Truth), Redis 7 (Cache & Rate Limiting), Apache Kafka 3.8 (KRaft) |
| **Gateway & Infra** | Nginx API Gateway, Docker & Docker Compose, GitHub Actions CI |
| **Observability** | OpenTelemetry Collector, Prometheus, Grafana |

---

## HLD Architecture Diagram

```mermaid
flowchart TB
    Client["React + TypeScript SPA"] -->|"HTTPS / REST"| Nginx["Nginx API Gateway (:80)"]

    Nginx -->|"/api/v1/auth/*"| AuthSvc["auth-service (:8081)"]
    Nginx -->|"/api/v1/events*, /api/v1/shows"| CatalogSvc["catalog-service (:8082)"]
    Nginx -->|"/api/v1/shows/*/seats"| InvSvc["inventory-service (:8083)"]
    Nginx -->|"/api/v1/bookings*, /api/v1/users/me/bookings"| BookSvc["booking-service (:8084)"]
    Nginx -->|"/api/v1/payments*, /api/v1/webhooks/*"| PaySvc["payment-service (:8085)"]

    PG[("PostgreSQL 16 (Schema-Isolated)")]
    Redis[("Redis 7 (Cache & Rate Limit)")]
    Kafka[["Apache Kafka KRaft + DLQ"]]

    AuthSvc & CatalogSvc & InvSvc & BookSvc & PaySvc --> PG
    InvSvc <--> Redis
    BookSvc & InvSvc & PaySvc -->|"Outbox Relay"| Kafka
    Kafka -->|"Manual Offset + Inbox Dedup"| NotifSvc["notification-service"]
```

---

## LLD Class Diagram (Core Domain)

```mermaid
classDiagram
    class Booking {
        -BookingId id_
        -shared_ptr~IBookingState~ state_
        -Money total_amount_
        +MarkHeld(ReservationId, expires_at)
        +MarkPaymentPending()
        +Confirm(now)
        +Cancel(now)
    }
    class IBookingState {
        <<interface>>
        +Hold()
        +StartPayment()
        +Confirm()
        +FailPayment()
        +Expire()
        +Cancel()
        +StartRefund()
        +CompleteRefund()
    }
    class IPricingStrategy {
        <<interface>>
        +CalculateSeatPrice(Show, ShowSeat, PricingContext)
    }
    class IPaymentGateway {
        <<interface>>
        +Charge(PaymentId, Money)
        +QueryStatus(providerTxId)
        +Refund(providerTxId, Money)
    }
    class BookingWorkflowFacade {
        +SelectAndHoldSeats(...)
        +CheckoutAndPay(...)
        +CancelAndRefund(...)
    }
    Booking --> IBookingState : State Pattern
    PricingService --> IPricingStrategy : Strategy Pattern
    PaymentService --> IPaymentGateway : Adapter + Factory
    BookingWorkflowFacade --> BookingService
    BookingWorkflowFacade --> SeatInventoryService
    BookingWorkflowFacade --> PaymentService
```

---

## Database ER Diagram

```mermaid
erDiagram
    USERS ||--o{ REFRESH_TOKENS : "has"
    USERS ||--o{ BOOKINGS : "places"
    VENUES ||--o{ AUDITORIUMS : "contains"
    AUDITORIUMS ||--o{ SEATS : "defines"
    EVENTS ||--o{ SHOWS : "scheduled_as"
    SHOWS ||--o{ SHOW_SEATS : "materializes"
    BOOKINGS ||--o{ BOOKING_ITEMS : "contains"
    BOOKINGS ||--o{ PAYMENTS : "paid_by"
    PAYMENTS ||--o{ REFUNDS : "refunded_by"
```

---

## Booking & Payment Sequence Diagrams

### Seat Reservation Flow
```mermaid
sequenceDiagram
    autonumber
    actor User
    participant GW as Nginx Gateway
    participant Book as booking-service
    participant PG as PostgreSQL
    User->>GW: POST /api/v1/bookings (Idempotency-Key, showId, seatIds)
    GW->>Book: Forward with JWT
    Note over Book,PG: Sort seatIds ascending to prevent deadlocks
    Book->>PG: BEGIN; UPDATE show_seats SET status='RESERVED' WHERE status='AVAILABLE' OR expired
    alt All seats updated
        Book->>PG: INSERT bookings (HELD) + outbox_events; COMMIT
        Book-->>User: 201 Created (5m countdown)
    else Any seat unavailable
        Book->>PG: ROLLBACK
        Book-->>User: 409 Conflict
    end
```

### Payment & Saga Compensation Flow
```mermaid
sequenceDiagram
    autonumber
    actor User
    participant Pay as payment-service
    participant GW as Mock Gateway (UPI/Card)
    participant PG as PostgreSQL
    participant Kafka as Kafka
    User->>Pay: POST /api/v1/payments (Idempotency-Key)
    Pay->>PG: Persist PROCESSING (Close TX before external call)
    Pay->>GW: Charge(paymentId, amount)
    alt Succeeded
        Pay->>PG: Mark SUCCEEDED + Outbox(PaymentSucceeded)
        Kafka->>Pay: Confirm Booking & Seats (CONFIRMED / BOOKED)
    else Failed
        Pay->>PG: Mark FAILED + Outbox(PaymentFailed)
        Kafka->>Pay: Compensate -> PAYMENT_FAILED + Release Seats
    end
```

---

## Concurrency Handling & Design Patterns

- **Concurrency Control:** Multi-seat reservations deduplicate and sort `seat_id`s lexicographically before acquiring PostgreSQL row locks (`SET LOCAL lock_timeout = '2000ms'`), eliminating circular-wait deadlocks. Redis is used only for fast caching/rate limiting and is **never** the sole authority against double booking.
- **Design Patterns Implemented:**
  - **State Pattern:** `IBookingState` (`apps/backend/libs/domain/src/BookingState.cpp`)
  - **Strategy Pattern:** `IPricingStrategy` (`StandardTier`, `PeakOccupancy`, `EarlyBird`)
  - **Observer Pattern:** `DomainEventBus` & `NotificationService`
  - **Repository Pattern:** Pure domain interfaces (`Repositories.hpp`) decoupled from `PgRepositories`
  - **Adapter & Factory Patterns:** `IPaymentGateway`, `MockUPIGateway`, `MockCardGateway`, `MockPaymentFailureGateway`, `PaymentGatewayFactory`
  - **Facade Pattern:** `BookingWorkflowFacade`

---

## Documentation Index

- **API Specification:** [docs/API_SPECIFICATION.md](docs/API_SPECIFICATION.md) & [docs/openapi.yaml](docs/openapi.yaml)
- **Architecture & Decisions:** [docs/HLD.md](docs/HLD.md), [docs/LLD.md](docs/LLD.md), [docs/SYSTEM_ARCHITECTURE.md](docs/SYSTEM_ARCHITECTURE.md), [docs/ARCHITECTURE_DECISIONS.md](docs/ARCHITECTURE_DECISIONS.md), [docs/DOMAIN_DESIGN.md](docs/DOMAIN_DESIGN.md)
- **Database & Microservices:** [docs/DATABASE_SCHEMA.md](docs/DATABASE_SCHEMA.md), [docs/MICROSERVICES_MIGRATION.md](docs/MICROSERVICES_MIGRATION.md)
- **Production & Portfolio Docs:** [docs/INTERVIEW_PREPARATION.md](docs/INTERVIEW_PREPARATION.md), [docs/TRADEOFFS.md](docs/TRADEOFFS.md), [docs/FAILURE_SCENARIOS.md](docs/FAILURE_SCENARIOS.md), [docs/OPERATIONS_RUNBOOK.md](docs/OPERATIONS_RUNBOOK.md), [docs/THREAT_MODEL.md](docs/THREAT_MODEL.md), [docs/VERIFICATION_REPORT.md](docs/VERIFICATION_REPORT.md), [docs/CONTRIBUTING.md](docs/CONTRIBUTING.md)

---

## Installation, Local Setup & Deployment

### Prerequisites
- **Docker Deployment:** Docker + Docker Compose v2
- **Local C++20 Build:** CMake >= 3.24, Ninja, GCC 13+ / Clang 16+ / MSVC, Drogon, `libpq`, `hiredis`, `librdkafka++`, `nlohmann-json`, GoogleTest
- **Frontend:** Node.js >= 20, npm >= 10

### Environment Variables
Copy `.env.example` to `.env` (never commit real secrets):
```bash
cp .env.example .env
```
Key variables: `POSTGRES_HOST`, `POSTGRES_PORT`, `POSTGRES_DB`, `POSTGRES_USER`, `POSTGRES_PASSWORD`, `REDIS_HOST`, `KAFKA_BOOTSTRAP_SERVERS`, `JWT_SECRET` (>= 16 chars), `WEBHOOK_HMAC_SECRET`, `GATEWAY_PORT`.

### Start Full Distributed Stack (Docker Compose)
```bash
./scripts/start-dev.sh
```
Or manually:
```bash
docker compose -f infrastructure/docker/docker-compose.microservices.yml --env-file .env up --build -d
```
Apply migrations & dev seed data:
```bash
./scripts/migrate.sh
```
Shutdown:
```bash
./scripts/stop-dev.sh
```

---

## Testing & Load-Testing Instructions

### C++20 Unit, Concurrency, Saga & Observability Tests
```bash
cmake -S apps/backend/libs/auth -B build/auth -G Ninja -DSEATWISE_AUTH_BUILD_TESTS=ON -DSEATWISE_DOMAIN_BUILD_DEMO=OFF
cmake --build build/auth --parallel && ctest --test-dir build/auth --output-on-failure

cmake -S apps/backend/libs/messaging -B build/msg -G Ninja -DSEATWISE_MESSAGING_BUILD_TESTS=ON -DSEATWISE_DOMAIN_BUILD_TESTS=OFF -DSEATWISE_DOMAIN_BUILD_DEMO=OFF
cmake --build build/msg --parallel && ctest --test-dir build/msg --output-on-failure

cmake -S apps/backend/libs/observability -B build/obs -G Ninja -DSEATWISE_OBS_BUILD_TESTS=ON -DSEATWISE_DOMAIN_BUILD_TESTS=OFF -DSEATWISE_DOMAIN_BUILD_DEMO=OFF
cmake --build build/obs --parallel && ctest --test-dir build/obs --output-on-failure
```

### Frontend Checks
```bash
cd apps/frontend
npm install
npm run typecheck
npm run lint
npm test
npm run build
```

### Load Testing (k6) & E2E (Playwright)
```bash
k6 run -e LOAD_PROFILE=stress tests/load/seatwise-load.js
npx playwright test --config=tests/e2e/playwright.config.ts
```

---

## Known Limitations & Future Improvements

- **Simulated Payment Gateways & Email:** Payments and emails use deterministic mock adapters (`MockUPIGateway`, `MockCardGateway`, `MockEmailProvider`) rather than live Stripe/Razorpay or SMTP credentials.
- **Single-Region PostgreSQL:** Uses single-primary PostgreSQL; horizontal scaling across regions would require read replicas, Citus/sharding by `show_id`, or CockroachDB.
- **gRPC Wire Stubs:** Protobuf contracts (`shared/proto/*.proto`) are defined and ready, while in-process/REST adapters are wired by default until full gRPC codegen is enabled in CI.
