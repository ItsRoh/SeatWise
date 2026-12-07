# Interview Preparation Guide: SeatWise

This guide answers core systems-design and engineering questions using **actual implementation references** in the SeatWise repository.

---

### 1. Why C++20?
- **Deterministic Tail Latency:** Zero garbage-collection pauses during high-concurrency reservation spikes.
- **Type & Memory Safety:** Strong typed IDs (`StrongId<Tag>` in `apps/backend/libs/domain/include/seatwise/domain/Types.hpp`), RAII, `std::variant`-based `Result<T>`, and `std::ranges`/`std::latch` for concurrency stress testing (`tests/unit/concurrency_test.cpp`).

### 2. Why Drogon?
- Non-blocking, coroutine-capable C++20 HTTP framework with native async PostgreSQL (`DbClientPtr`) and Redis (`RedisClientPtr`) pools, cleanly wrapped behind `apps/backend/libs/infra_pg/` and `apps/backend/libs/infra_redis/`.

### 3. Why PostgreSQL?
- **ACID Guarantees & Row-Level Locking:** `PgSeatReservationEngine::ReserveSeatsAtomic` (`apps/backend/libs/infra_pg/src/PgReservationEngine.cpp`) relies on `UPDATE inventory.show_seats ... WHERE status = 'AVAILABLE' OR (status = 'RESERVED' AND reserved_until <= NOW())` and `UNIQUE (show_id, seat_id)` (`database/migrations/001_init_schemas.sql`).
- **Server-Side Clock Authority:** Expiration checks use PostgreSQL `NOW()`, eliminating clock skew across application nodes.

### 4. Why Redis?
- Used **strictly** for fast seat-map read caching (`RedisSeatCache`), Pub/Sub invalidation (`show_updates:{showId}`), and fixed-window rate limiting (`RedisRateLimiter`) in `apps/backend/libs/infra_redis/src/RedisSeatCache.cpp`.
- Never used as the sole guarantee against double booking; Redis outages degrade gracefully to PostgreSQL reads.

### 5. Why Kafka?
- Durable, replayable event log (`seatwise.booking.events`, `seatwise.inventory.events`, `seatwise.payment.events`, `seatwise.dlq`) decoupling booking/payment commits from email notifications (`NotificationWorker`) and real-time analytics (`AnalyticsConsumer`) in `apps/backend/libs/messaging/`.

### 6. How does double booking get prevented?
1. **Canonical Lock Ordering:** `seat_ids` are deduplicated and sorted ascending before locking (`PgReservationEngine.cpp`, `Services.cpp`) to prevent circular-wait deadlocks (`40P01`).
2. **Conditional Atomic Update + `lock_timeout`:** `SET LOCAL lock_timeout = '2000ms'` bounds contention, and `UPDATE ... WHERE status = 'AVAILABLE' OR expired` ensures only 1 transaction wins.
3. **Database Constraints:** `UNIQUE (show_id, seat_id)` on `inventory.show_seats` and `uq_payments_active_booking` on `payment.payments`.

### 7. How does the booking saga work?
Implemented in `BookingSagaOrchestrator` (`apps/backend/libs/domain/src/BookingSaga.cpp`):
1. `SelectAndHoldSeats` reserves seats (`HELD`).
2. `ExecutePaymentStep` marks booking `PAYMENT_PENDING` and payment `PROCESSING` in DB, **closes the DB transaction**, and calls `IPaymentGateway::Charge(...)`.
3. On `Succeeded`: confirms seats (`BOOKED`) and booking (`CONFIRMED`). On `Failed`: marks booking `PAYMENT_FAILED` and releases seats (`AVAILABLE`).

### 8. How are duplicate payments handled?
- `IIdempotencyStore` / `messaging.idempotency_keys` (`Idempotency-Key` header) returns the original `Payment` without re-charging the gateway (`BookingSagaTest.IdempotentPaymentPreventsDuplicateGatewayCharges`).
- `uq_payments_active_booking` in `database/migrations/002_payment_idempotency_and_audit.sql` enforces at most one active/succeeded payment per `booking_id`.
- `IWebhookDeduplicator` / `payment.webhook_events` deduplicates webhooks by `provider_event_id`.

### 9. How does the outbox pattern work?
- `PgBookingRepository::Save` and `PgSeatReservationEngine::ReserveSeatsAtomic` insert into `messaging.outbox_events` in the **same PostgreSQL transaction** as domain state changes.
- `OutboxRelay::RelayPendingBatch` (`OutboxAndConsumer.cpp`) polls `PENDING` rows (`FOR UPDATE SKIP LOCKED`), publishes to Kafka, and marks them `PUBLISHED` (or retries with backoff -> `FAILED_DLQ`).

### 10. What happens if Kafka goes down?
- Bookings and payments **still succeed** because they commit to PostgreSQL + `messaging.outbox_events`.
- `OutboxRelay` retries pending rows with exponential backoff until Kafka recovers (`OutboxReliabilityTest.SurvivesKafkaOutageAndRecoversWhenBrokerRestarts`).

### 11. How do services communicate?
- **External Client -> Gateway -> Services:** REST/JSON over HTTP via Nginx (`infrastructure/nginx/nginx.microservices.conf`).
- **Synchronous Internal:** gRPC contracts (`shared/proto/inventory.proto`, `payment.proto`, `catalog.proto`) protected by `CircuitBreaker`.
- **Asynchronous Domain Events:** Apache Kafka (`EventEnvelope` v1.0).

### 12. How would the system scale to 1,000,000 users?
- **Read Path:** Scale `catalog-service` and `inventory-service` horizontally behind Nginx; absorb hot-show `GET /shows/{id}/seats` traffic with Redis caching + CDN/edge caching.
- **Write Path:** Shard PostgreSQL by `show_id` (or `city`/tenant) so hot shows don't share locks; partition Kafka topics by `aggregate_id`; scale `notification-service` and `analytics-consumer` consumer groups horizontally.

### 13. What are the consistency guarantees?
- **Strong Consistency (ACID):** Seat ownership (`inventory.show_seats`), booking state (`booking.bookings`), and payment ledger (`payment.payments`).
- **Eventual Consistency (At-Least-Once):** Notifications, waitlist alerts, and analytics projections via Outbox + Kafka + `IInboxDeduplicator`.

### 14. What are the system bottlenecks?
- Single-primary PostgreSQL row-lock contention on a single viral show's `show_seats` rows; mitigated via `lock_timeout = '2000ms'`, Nginx `booking_rate` limiting, and Redis read caching.

### 15. What are the trade-offs of the architecture?
- See [TRADEOFFS.md](TRADEOFFS.md) for detailed trade-offs (Pessimistic SQL vs. Redis Redlock, Modular Monolith first vs. Microservices, Orchestrated Saga vs. Choreography, At-least-once + Dedup vs. 2PC).
