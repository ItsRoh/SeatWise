# Implementation Roadmap: SeatWise

**Version:** 1.0  
**Strategy:** Incremental vertical slices starting with a strictly modular C++20 monolith, validated by concurrency tests at every step, culminating in microservices extraction, full observability, and CI/CD.

---

## Milestone 1: Repository, Build System & Local Infrastructure
- **Scope:**
  - Initialize CMake project structure (`backend/CMakeLists.txt`, `libs/*`, `apps/monolith`, `tests/`).
  - Configure `vcpkg` / Conan or system dependencies: `Drogon`, `libpqxx` / Drogon PG, `hiredis`, `librdkafka`, `gRPC` + `Protobuf`, `GoogleTest`, `opentelemetry-cpp`, `prometheus-cpp`.
  - Create `docker-compose.yml` with PostgreSQL 16, Redis 7, Apache Kafka (KRaft mode), Nginx, Prometheus, Grafana, and OpenTelemetry Collector.
  - Author versioned SQL migrations (`Flyway` / `goose` / custom C++ migration runner) for all 6 schemas.
- **Verification Gate:** `docker compose up` healthy; `cmake --build` compiles skeleton monolith + runs empty GoogleTest suite.

## Milestone 2: Core Common, Auth & Event Catalog Modules
- **Scope:**
  - Implement `seatwise_common`: `Result<T>`, `PgTransactionScope` with deadlock retry, `IdempotencyGuard`, `OutboxWriter`, JSON structured logger, JWT + Argon2id helpers.
  - Implement `seatwise_auth`: Register, Login, Refresh Token rotation, RBAC middleware (`CUSTOMER`, `ORGANIZER`, `ADMIN`).
  - Implement `seatwise_catalog`: Venues, Auditoriums, Seat Layouts, Events, Shows, and Show Publishing (which materializes `inventory.show_seats`).
- **Verification Gate:** Unit tests for JWT/RBAC and seat layout generation; integration tests for Auth & Catalog REST endpoints.

## Milestone 3: Inventory Locking, Booking Saga & Expiration Sweeper
- **Scope:**
  - Implement `seatwise_inventory`: `SeatLockManager` (canonical sorting + `SELECT ... FOR UPDATE`), Redis seat-map cache + Pub/Sub SSE stream, `ExpirationSweeper` (5s background release), FIFO `Waitlist` management.
  - Implement `seatwise_booking`: `ReserveBooking` with `Idempotency-Key`, `Booking` state machine, ticket & signed QR payload generation, cancellation workflow.
- **Verification Gate (Critical):** Multi-threaded C++ integration test spawning **50 concurrent threads** attempting to reserve overlapping seats -> assert **exactly 1 winner** and **0 double bookings**.

## Milestone 4: Mock Payment Gateway, Webhooks, Kafka Outbox & Notifications
- **Scope:**
  - Implement `MockPaymentGateway` (configurable latency, success/failure/timeout simulation, HMAC-SHA256 signed webhooks with retry simulation).
  - Implement `seatwise_payment`: `CreatePaymentIntent` (idempotent), `ProcessWebhook` (deduplicated via `webhook_events`), `InitiateRefund`, `CONFLICT_REFUNDED` late-webhook handling.
  - Implement `OutboxRelay` publishing to Kafka and `seatwise_notification` consuming events idempotently to record simulated emails & waitlist alerts.
- **Verification Gate:** End-to-end payment + duplicate webhook + late-expiration conflict refund integration tests pass.

## Milestone 5: Frontend Application (React + TypeScript + Vite)
- **Scope:**
  - Build responsive SPA with:
    - Auth pages (Login/Register) and role-aware navigation.
    - Event discovery & show selection.
    - Interactive **Real-Time Seat Map** (SSE live updates, section colors, 5-minute reservation countdown timer).
    - Checkout & Mock Payment simulator UI, Ticket viewer (QR code), Booking History, Cancellation, and Waitlist join/leave.
    - **Organizer Dashboard:** Venue/Event/Show builders + occupancy & revenue charts.
    - **Admin Dashboard:** System health, outbox/DLQ monitor, active holds.
- **Verification Gate:** Frontend TypeScript build (`tsc --noEmit && vite build`) clean; full E2E user journey verified.

## Milestone 6: Microservices Extraction (gRPC) & Production Observability
- **Scope:**
  - Implement `.proto` contracts and `GrpcInventoryAdapter` / `GrpcPaymentAdapter` with `CircuitBreaker` and deadlines.
  - Split `apps/services/` binaries (`auth-svc`, `catalog-svc`, `inventory-svc`, `booking-svc`, `payment-svc`, `notification-svc`) behind Nginx API Gateway in `docker-compose.microservices.yml`.
  - Wire OpenTelemetry tracing, Prometheus `/metrics`, and pre-built Grafana dashboards.
  - Configure GitHub Actions CI pipeline (build, GoogleTest unit + Postgres/Redis/Kafka service-container integration tests, frontend lint/build).
- **Verification Gate:** Microservices Docker Compose stack passes full concurrent booking & observability smoke tests.
