# Architecture Decision Records (ADRs) & Potential Design Flaws

This document records the critical architectural decisions made for **SeatWise**, their justifications, trade-offs, and **proactively identified design flaws** with mitigations.

---

## ADR-001: PostgreSQL as Authoritative Source of Truth for Seat Ownership

- **Status:** Accepted
- **Context:** In high-concurrency ticket booking, teams often use Redis `SETNX` / Redlock as the primary lock for seats. However, Redis is an in-memory store where persistence is asynchronous (AOF/RDB), failovers can lose acknowledged writes, and TTL expiration does not atomically synchronize with SQL booking records.
- **Decision:** **PostgreSQL** is the sole authoritative source of truth for seat ownership (`show_seats` table). Seat reservations acquire row-level locks via `SELECT ... FOR UPDATE` inside an ACID transaction. Redis is used **strictly** as a read-through cache, SSE Pub/Sub fan-out bus, and hot-key rate limiter/early-rejection hint.
- **Consequences:**
  - *Pros:* Zero double bookings even during Redis restarts, network partitions, or cache eviction; full ACID guarantees between `show_seats` and `bookings`.
  - *Cons:* Hot-show write throughput is bounded by PostgreSQL row-lock contention, requiring careful deadlock avoidance and connection pooling.

---

## ADR-002: Modular Monolith First, Evolving to Microservices via Interface Abstraction

- **Status:** Accepted
- **Context:** Building 6 distributed microservices from day one introduces premature operational complexity (distributed debugging, schema drift, network serialization overhead) before domain boundaries are validated.
- **Decision:** Implement SeatWise initially as a **Modular Monolith** in C++20/Drogon with 6 isolated CMake libraries (`auth`, `catalog`, `inventory`, `booking`, `payment`, `notification`). Cross-domain calls go strictly through abstract C++ service interfaces (e.g., `IInventoryGateway`, `IPaymentGateway`) and an in-process/Kafka event bus. Each domain owns its own PostgreSQL schema/tables (no cross-domain SQL joins).
- **Consequences:**
  - *Pros:* Fast local iteration, single-binary debugging, zero-cost in-process calls initially, and a mechanical 1-to-1 swap to gRPC clients when extracting services.
  - *Cons:* Requires discipline (enforced by CMake target link visibility and code review) to prevent cross-domain table joins or shared mutable state.

---

## ADR-003: Deadlock-Free Multi-Seat Locking via Canonical Ordering

- **Status:** Accepted
- **Context:** A user booking seats `[A10, A11]` concurrently with another user booking `[A11, A10]` can cause a classic PostgreSQL deadlock (`40P01`) if locks are acquired in request order.
- **Decision:** Always sort requested `seat_id`s in ascending lexicographical/UUID order **before** executing `SELECT ... FROM show_seats WHERE show_id = $1 AND seat_id = ANY($2) ORDER BY seat_id ASC FOR UPDATE`.
- **Consequences:**
  - *Pros:* Mathematically eliminates circular wait conditions across concurrent multi-seat transactions.
  - *Cons:* Minimal CPU overhead to sort <= 10 UUIDs in memory.

---

## ADR-004: C++20 + Drogon + gRPC + PostgreSQL + Kafka Justification

| Technology | Justification |
| :--- | :--- |
| **C++20** | Deterministic memory management, zero GC pauses under tail-latency spikes, `std::expected`-style error handling, coroutines (`co_await`) in Drogon for high-concurrency I/O. |
| **Drogon** | High-performance non-blocking C++20 web framework with native PostgreSQL async ORM/client, Redis client, coroutine support, and low overhead. |
| **gRPC (Protobuf)** | Strongly typed internal contracts, HTTP/2 multiplexing, deadlines/timeouts, and clean boundary definition between Booking, Inventory, and Payment services. |
| **PostgreSQL** | ACID transactions, `SELECT ... FOR UPDATE`, partial indexes, `TIMESTAMPTZ` server-side clock consistency, and transactional outbox reliability. |
| **Redis** | Sub-millisecond seat-map caching, Pub/Sub for real-time SSE updates, sliding-window rate limiting at the API edge. |
| **Apache Kafka** | Durable event log for decoupled workflows (notifications, analytics, waitlist triggers, audit trail) with replayability and consumer-group scaling. |

---

## ADR-005: Transactional Outbox Pattern for Kafka Event Publishing

- **Status:** Accepted
- **Context:** Writing to PostgreSQL and then calling `kafka_producer.send()` creates a dual-write hazard: if the process crashes after `COMMIT` but before Kafka acknowledges, downstream services (Notification, Analytics, Waitlist) never receive the event.
- **Decision:** Every state-changing transaction writes its domain event into an `outbox_events` table in the **same PostgreSQL transaction**. A dedicated Outbox Relay worker polls/listens (`LISTEN/NOTIFY` + polling fallback) and publishes events to Kafka, marking them `PUBLISHED`.
- **Consequences:**
  - *Pros:* At-least-once delivery guarantee; zero lost domain events.
  - *Cons:* Downstream consumers must be **idempotent** (handled via `processed_events` table keyed by `event_id`).

---

## ADR-006: Hybrid Reservation Expiration (Background Sweeper + Lazy Evaluation)

- **Status:** Accepted
- **Context:** Relying solely on Redis keyspace notifications (`__keyevent@0__:expired`) is unreliable because Redis does not guarantee immediate expiration delivery under memory pressure or network drops.
- **Decision:** Use a two-pronged approach in PostgreSQL:
  1. **Lazy Evaluation:** Any seat read or reservation attempt treats `status = 'RESERVED' AND reserved_until < NOW()` as `AVAILABLE` (and can atomically reclaim it).
  2. **Background Sweeper:** A periodic worker runs every 5 seconds to batch-release expired reservations (`UPDATE show_seats ... WHERE status = 'RESERVED' AND reserved_until < NOW()`), update `bookings` to `EXPIRED`, invalidate Redis cache, and emit `ReservationExpired` to Kafka (triggering waitlist notifications).

---

## Proactive Identification of Potential Design Flaws & Mitigations

| # | Potential Design Flaw | Impact | Mitigation Strategy |
| :--- | :--- | :--- | :--- |
| **1** | **Payment Webhook Arrives Just After 5-Min TTL Expires** | User is charged, but sweeper already released the seat to someone else. | 1. Grace window: Sweeper releases seats at `TTL + 15s` while UI countdown is `5:00`.<br>2. If seat was already re-booked by another user when late `PaymentSucceeded` arrives, Booking Saga detects conflict, **automatically triggers a refund**, and marks booking `CONFLICT_REFUNDED` + notifies user. |
| **2** | **Thundering Herd on Popular Show Release** | Thousands of users hit `GET /shows/{id}/seats` and `POST /bookings/reserve` simultaneously, exhausting DB connections. | 1. Cache seat map in Redis with 1–2s short TTL + Pub/Sub invalidation.<br>2. Use `FOR UPDATE NOWAIT` or short `lock_timeout` (e.g., `2s`) so blocked threads fail fast with `409 Conflict` / `503 Retry-After` instead of piling up.<br>3. Nginx rate limiting per IP/user. |
| **3** | **Duplicate Payment on Client Retry / Double-Click** | Customer charged twice for the same booking. | Require `Idempotency-Key` on `POST /payments` and `POST /bookings/reserve`. Store `(idempotency_key, request_hash, response_payload)` in PostgreSQL with `UNIQUE` constraint. |
| **4** | **Stale Read Cache in Redis After Seat State Change** | User sees a seat as `AVAILABLE` when it was just reserved. | Never trust Redis for reservation writes (PostgreSQL `FOR UPDATE` rejects stale attempts with `409`). Publish invalidation on commit + short cache TTL (5s safety net). |
| **5** | **Outbox Table Unbounded Growth** | `outbox_events` and `idempotency_keys` grow indefinitely, degrading index performance. | Partition or periodically archive/purge `PUBLISHED` outbox rows older than 7 days and expired idempotency keys older than 24–48 hours. |
| **6** | **Waitlist Notification Stampede** | 1 seat opens up and 500 waitlisted users are notified simultaneously, causing 499 disappointed users. | Notify only the top `N` (e.g., 1–3) eligible FIFO waitlist entries with a short priority window, or batch-notify sequentially as seats remain unclaimed. |
