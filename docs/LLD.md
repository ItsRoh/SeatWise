# Low-Level Design (LLD): SeatWise (C++20 / Drogon)

**Version:** 1.0  
**Scope:** CMake module topology, C++20 class relationships, domain interfaces, concurrency primitives, and resilience components.

---

## 1. CMake Modular Monolith Directory & Target Structure

```text
backend/
├── CMakeLists.txt
├── proto/                          # Protobuf / gRPC service definitions
│   ├── inventory.proto
│   ├── payment.proto
│   └── catalog.proto
├── libs/
│   ├── common/                     # seatwise_common (Result, Tracing, Metrics, PgTx, Outbox, Idempotency)
│   ├── auth/                       # seatwise_auth
│   ├── catalog/                    # seatwise_catalog
│   ├── inventory/                  # seatwise_inventory
│   ├── booking/                    # seatwise_booking
│   ├── payment/                    # seatwise_payment
│   └── notification/               # seatwise_notification
├── apps/
│   ├── monolith/                   # Phase 1-4: single Drogon executable linking all domain libs
│   └── services/                   # Phase 5: thin service entrypoints (booking_svc, inventory_svc, etc.)
└── tests/
    ├── unit/                       # GoogleTest unit tests (domain logic, state machines, sorting)
    └── integration/                # Multi-threaded Postgres concurrency & idempotency tests
```

### Dependency Rules (Enforced by CMake)
- `seatwise_booking` depends **only** on `seatwise_common` and abstract gateway headers (`IInventoryGateway.hpp`, `IPaymentGateway.hpp`, `ICatalogGateway.hpp`).
- Domain libraries **never** include each other's repository or model headers directly.

---

## 2. Core Class Diagram (Booking, Inventory & Payment)

```mermaid
classDiagram
    class IInventoryGateway {
        <<interface>>
        +ReserveSeats(ReserveSeatsCmd) Result~ReservationResult~
        +ConfirmSeats(ConfirmSeatsCmd) Result~void~
        +ReleaseSeats(ReleaseSeatsCmd) Result~void~
        +GetSeatMap(showId) Result~SeatMapView~
    }

    class InProcessInventoryAdapter {
        -InventoryService& service_
        +ReserveSeats(ReserveSeatsCmd) Result~ReservationResult~
        +ConfirmSeats(ConfirmSeatsCmd) Result~void~
        +ReleaseSeats(ReleaseSeatsCmd) Result~void~
    }

    class GrpcInventoryAdapter {
        -InventoryService::Stub stub_
        -CircuitBreaker breaker_
        +ReserveSeats(ReserveSeatsCmd) Result~ReservationResult~
        +ConfirmSeats(ConfirmSeatsCmd) Result~void~
        +ReleaseSeats(ReleaseSeatsCmd) Result~void~
    }

    IInventoryGateway <|.. InProcessInventoryAdapter
    IInventoryGateway <|.. GrpcInventoryAdapter

    class BookingService {
        -IBookingRepository& repo_
        -IInventoryGateway& inventory_
        -IPaymentGateway& payment_
        -IIdempotencyStore& idempotency_
        -IOutboxWriter& outbox_
        +ReserveBooking(ReserveCmd) Result~BookingDto~
        +InitiatePayment(PayCmd) Result~PaymentIntentDto~
        +HandlePaymentSucceeded(PaymentEvent) Result~void~
        +CancelBooking(CancelCmd) Result~void~
    }

    class InventoryService {
        -ISeatRepository& seatRepo_
        -IWaitlistRepository& waitlistRepo_
        -ISeatCache& redisCache_
        -IOutboxWriter& outbox_
        +ReserveSeats(ReserveSeatsCmd) Result~ReservationResult~
        +ConfirmSeats(ConfirmSeatsCmd) Result~void~
        +ReleaseSeats(ReleaseSeatsCmd) Result~void~
        +SweepExpiredReservations(batchSize) int
    }

    class PaymentService {
        -IPaymentRepository& repo_
        -IPaymentGatewayClient& mockGateway_
        -IIdempotencyStore& idempotency_
        -IOutboxWriter& outbox_
        +CreatePaymentIntent(CreateIntentCmd) Result~PaymentIntentDto~
        +ProcessWebhook(WebhookPayload, signature) Result~void~
        +InitiateRefund(RefundCmd) Result~RefundDto~
    }

    BookingService --> IInventoryGateway
    InProcessInventoryAdapter --> InventoryService
```

---

## 3. Key C++20 Engineering Abstractions

### 3.1 Error Handling (`seatwise::common::Result<T>`)
No exceptions are thrown for expected domain/business failures (seat conflict, expired reservation, invalid state transition).
- `DomainError`: `{ ErrorCode code; std::string message; std::optional<nlohmann::json> details; }`
- `ErrorCode`: `SeatUnavailable`, `ReservationExpired`, `InvalidStateTransition`, `IdempotencyConflict`, `Unauthorized`, `NotFound`, `TransientDbError`, `GatewayTimeout`.
- Mapped deterministically to HTTP status codes (`409`, `410`, `422`, `401`, `404`, `503`) at the Drogon controller boundary.

### 3.2 `PgTransactionScope` & Deadlock Retry
- Wraps Drogon's async/sync `DbClientPtr` transaction with RAII rollback on scope exit if `Commit()` was not called.
- `ExecuteWithRetry(fn, maxAttempts = 3)`: catches PostgreSQL SQLSTATE `40P01` (deadlock) and `40001` (serialization failure) and retries with exponential jitter (`10ms`, `25ms`, `50ms`).

### 3.3 `SeatLockManager` (Inventory Domain)
1. Validates `1 <= seatIds.size() <= 10` and deduplicates `seatIds`.
2. Sorts `seatIds` in ascending order (`std::ranges::sort(seatIds)`).
3. Sets `SET LOCAL lock_timeout = '2000ms'`.
4. Executes `SELECT id, seat_id, status, reserved_until, booking_id, price_minor, version FROM inventory.show_seats WHERE show_id = $1 AND seat_id = ANY($2) ORDER BY seat_id ASC FOR UPDATE`.
5. Verifies `returnedRows.size() == seatIds.size()` (ensuring all seats belong to the show).
6. Checks each seat: available iff `status == 'AVAILABLE' || (status == 'RESERVED' && reservedUntil < dbNow)`.
7. Collects any unavailable seat IDs and returns `ErrorCode::SeatUnavailable` with exact conflicting IDs.
8. Otherwise updates rows to `RESERVED`, increments `version`, writes `SeatsReserved` to `inventory.outbox_events`, commits, and fires Redis invalidation + Pub/Sub notification post-commit.

### 3.4 `IdempotencyGuard`
- Before executing a mutating command (`ReserveBooking`, `CreatePaymentIntent`):
  - Computes `request_hash = SHA256(canonical_json(request))`.
  - Attempts `INSERT INTO idempotency_keys (key, scope, request_hash, status) VALUES ($1, $2, $3, 'IN_PROGRESS') ON CONFLICT (key, scope) DO NOTHING`.
  - If conflict:
    - If `existing.request_hash != request_hash` -> return `422 Unprocessable Entity` (`IdempotencyKeyReusedWithDifferentPayload`).
    - If `existing.status == 'COMPLETED'` -> return stored `response_status` and `response_body`.
    - If `existing.status == 'IN_PROGRESS'` -> return `409 Conflict` (`RequestInProgress`).

### 3.5 `OutboxRelay` & `ExpirationSweeper` Background Workers
- **OutboxRelay:**
  - Runs on a dedicated worker thread / Drogon timer (`200ms` interval when active, `1000ms` idle).
  - Queries `SELECT * FROM <schema>.outbox_events WHERE status = 'PENDING' ORDER BY created_at ASC LIMIT 100 FOR UPDATE SKIP LOCKED`.
  - Publishes batch to Kafka (`librdkafka`) with `event_id` as message key (preserving per-aggregate ordering) and `traceparent` header.
  - Marks rows `PUBLISHED` with `published_at = NOW()`; on failure increments `retry_count` and sets `next_retry_at` with exponential backoff (moving to `FAILED_DLQ` after 10 attempts).
- **ExpirationSweeper:**
  - Runs every 5 seconds.
  - Finds expired reservations (`status = 'RESERVED' AND reserved_until < NOW() - INTERVAL '15 seconds'`, `LIMIT 200 FOR UPDATE SKIP LOCKED`).
  - Releases seats to `AVAILABLE`, emits `SeatsReleased` to outbox, and updates corresponding `PENDING_PAYMENT` bookings to `EXPIRED`.

### 3.6 `CircuitBreaker` (Phase 5 gRPC Resilience)
- Protects `Booking -> Payment` and `Booking -> Inventory` gRPC calls.
- States: `CLOSED` -> `OPEN` (after 50% failure rate over 20 requests or 5 consecutive timeouts) -> `HALF_OPEN` (after 15s cooldown, allowing 3 probe requests).
