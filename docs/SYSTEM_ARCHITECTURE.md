# System Architecture: SeatWise

**Version:** 1.0  
**Scope:** Service boundaries, domain ownership, lifecycles, concurrency control, and failure recovery.

---

## 1. Service Boundaries & Data Ownership Matrix

Each service owns its data exclusively. **Cross-service SQL joins are strictly forbidden.**

| Service | Owned Tables (PostgreSQL Schema) | Synchronous APIs | Asynchronous Events (Produced / Consumed) |
| :--- | :--- | :--- | :--- |
| **Auth Service** | `auth.users`, `auth.refresh_tokens` | REST: `/auth/*`, gRPC: `ValidateToken` | Produces: `UserRegistered` |
| **Event Catalog Service** | `catalog.venues`, `catalog.auditoriums`, `catalog.seats`, `catalog.events`, `catalog.shows` | REST: `/events/*`, `/venues/*`, gRPC: `GetShowSnapshot` | Produces: `ShowPublished`, `ShowCancelled` |
| **Inventory Service** | `inventory.show_seats`, `inventory.waitlist_entries`, `inventory.outbox_events` | REST: `/shows/{id}/seats`, `/shows/{id}/stream` (SSE), `/waitlist`, gRPC: `ReserveSeats`, `ConfirmSeats`, `ReleaseSeats` | Produces: `SeatsReserved`, `SeatsBooked`, `SeatsReleased` |
| **Booking Service** | `booking.bookings`, `booking.booking_items`, `booking.tickets`, `booking.idempotency_keys`, `booking.outbox_events` | REST: `/bookings/*`, `/analytics/organizer/*` | Produces: `BookingCreated`, `BookingConfirmed`, `BookingCancelled`, `BookingExpired`<br>Consumes: `PaymentSucceeded`, `PaymentFailed`, `SeatsReleased` |
| **Payment Service** | `payment.payments`, `payment.refunds`, `payment.webhook_events`, `payment.idempotency_keys`, `payment.outbox_events` | REST: `/payments/*`, `/webhooks/mock-gw`, gRPC: `CreatePaymentIntent`, `InitiateRefund` | Produces: `PaymentSucceeded`, `PaymentFailed`, `RefundCompleted` |
| **Notification Service** | `notification.notifications`, `notification.processed_events` | REST: `/notifications` | Consumes: `BookingConfirmed`, `BookingCancelled`, `PaymentFailed`, `SeatsReleased`, `RefundCompleted` |

---

## 2. Booking Lifecycle State Machine

```mermaid
stateDiagram-v2
    [*] --> PENDING_PAYMENT : ReserveSeats succeeds (5m TTL)
    PENDING_PAYMENT --> CONFIRMED : PaymentSucceeded + ConfirmSeats OK
    PENDING_PAYMENT --> EXPIRED : 5m TTL elapsed (Sweeper / Lazy)
    PENDING_PAYMENT --> CANCELLED : User cancels before payment
    PENDING_PAYMENT --> CONFLICT_REFUNDED : Late PaymentSucceeded after seats re-booked
    CONFIRMED --> CANCELLED : User cancels within allowed window -> ReleaseSeats + Refund
    CONFIRMED --> COMPLETED : Show end_time passed
    EXPIRED --> [*]
    CANCELLED --> [*]
    CONFLICT_REFUNDED --> [*]
    COMPLETED --> [*]
```

---

## 3. Payment Lifecycle State Machine

```mermaid
stateDiagram-v2
    [*] --> INITIATED : CreatePaymentIntent (Idempotency-Key)
    INITIATED --> PROCESSING : Dispatched to Mock Gateway
    PROCESSING --> SUCCEEDED : Webhook payment.succeeded
    PROCESSING --> FAILED : Webhook payment.failed / timeout
    SUCCEEDED --> REFUND_PENDING : Cancellation or Conflict Refund
    REFUND_PENDING --> REFUNDED : Gateway refund confirmed
    FAILED --> [*]
    REFUNDED --> [*]
```

---

## 4. Sequence Diagrams

### 4.1 Concurrent Seat Reservation & Booking Flow

```mermaid
sequenceDiagram
    autonumber
    actor User
    participant GW as Nginx Gateway
    participant Book as Booking Service
    participant Inv as Inventory Service
    participant PG as PostgreSQL
    participant Redis as Redis Cache/PubSub
    participant Kafka as Kafka (via Outbox)

    User->>GW: POST /api/v1/bookings/reserve (Idempotency-Key, showId, [S12, S10])
    GW->>Book: Forward with JWT Claims
    Book->>PG: Check idempotency_keys
    Book->>Inv: ReserveSeats(showId, [S10, S12], bookingId, 300s)
    Note over Inv: Sort seatIds ascending [S10, S12] to prevent deadlocks
    Inv->>PG: BEGIN; SELECT ... FROM show_seats WHERE ... ORDER BY seat_id FOR UPDATE
    alt All seats AVAILABLE (or expired RESERVED)
        Inv->>PG: UPDATE show_seats SET status='RESERVED', reserved_until=NOW()+5m
        Inv->>PG: INSERT outbox_events (SeatsReserved); COMMIT
        Inv->>Redis: DEL seatmap:{showId} + PUBLISH show_updates:{showId}
        Inv-->>Book: ReservationSuccess(expiresAt, priceBreakdown)
        Book->>PG: INSERT bookings (PENDING_PAYMENT) + booking_items + idempotency_keys + outbox
        Book-->>User: 201 Created (bookingId, expiresAt, totalAmount)
    else Any seat RESERVED (active) or BOOKED
        Inv->>PG: ROLLBACK
        Inv-->>Book: SeatConflictError(conflictingSeatIds)
        Book-->>User: 409 Conflict (unavailable seats)
    end
    Inv-->>Kafka: Outbox Relay publishes SeatsReserved
```

### 4.2 Idempotent Payment & Webhook Confirmation Flow

```mermaid
sequenceDiagram
    autonumber
    actor User
    participant Book as Booking Service
    participant Pay as Payment Service
    participant GW as Mock Payment Gateway
    participant Inv as Inventory Service
    participant PG as PostgreSQL
    participant Kafka as Kafka

    User->>Book: POST /api/v1/bookings/{id}/pay (Idempotency-Key)
    Book->>Pay: gRPC CreatePaymentIntent(bookingId, amount, idempotencyKey)
    Pay->>PG: Check idempotency_keys -> Create payment (INITIATED)
    Pay->>GW: POST /mock-gw/charge (paymentId, amount, callbackUrl)
    GW-->>Pay: 202 Accepted (providerTxId)
    Pay-->>Book: PaymentIntent(status=PROCESSING)
    Book-->>User: 202 Accepted

    Note over GW,Pay: Async Webhook (may be retried by gateway)
    GW->>Pay: POST /api/v1/webhooks/mock-gw (HMAC Signature, eventId, status=SUCCEEDED)
    Pay->>Pay: Verify HMAC-SHA256 Signature
    Pay->>PG: INSERT webhook_events (UNIQUE eventId)
    alt Duplicate eventId
        Pay-->>GW: 200 OK (Already Processed)
    else New eventId
        Pay->>PG: UPDATE payments SET status='SUCCEEDED' + INSERT outbox(PaymentSucceeded); COMMIT
        Pay-->>GW: 200 OK
    end

    Kafka->>Book: Consume PaymentSucceeded
    Book->>Inv: gRPC ConfirmSeats(bookingId, showId, seatIds)
    alt Seats still RESERVED for this bookingId
        Inv->>PG: UPDATE show_seats SET status='BOOKED', reserved_until=NULL
        Inv-->>Book: Confirmed
        Book->>PG: UPDATE bookings SET status='CONFIRMED' + INSERT tickets + outbox(BookingConfirmed)
    else Seats expired & re-booked by another user
        Inv-->>Book: ReservationLostConflict
        Book->>PG: UPDATE bookings SET status='CONFLICT_REFUNDED'
        Book->>Pay: gRPC InitiateRefund(paymentId, reason='SEAT_EXPIRED_CONFLICT')
    end
```

### 4.3 Automatic Expiration Recovery & Waitlist Notification

```mermaid
sequenceDiagram
    autonumber
    participant Sweeper as Expiration Sweeper (5s)
    participant Inv as Inventory Service
    participant PG as PostgreSQL
    participant Redis as Redis
    participant Kafka as Kafka
    participant Notif as Notification Service

    loop Every 5 seconds
        Sweeper->>Inv: ReleaseExpiredReservations(batchSize=200)
        Inv->>PG: BEGIN; SELECT ... FROM show_seats WHERE status='RESERVED' AND reserved_until < NOW() - INTERVAL '15 seconds' FOR UPDATE SKIP LOCKED
        Inv->>PG: UPDATE show_seats SET status='AVAILABLE', booking_id=NULL, reserved_until=NULL
        Inv->>PG: INSERT outbox_events (SeatsReleased); COMMIT
        Inv->>Redis: DEL seatmap:{showId} + PUBLISH show_updates:{showId}
    end

    Kafka->>Notif: Consume SeatsReleased(showId, releasedCount)
    Notif->>PG: Fetch top N FIFO waitlist_entries for showId
    Notif->>PG: Mark waitlist entries NOTIFIED + INSERT notifications
```

---

## 5. Concurrency & Locking Strategy

1. **PostgreSQL Row-Level Pessimistic Locking (`SELECT ... FOR UPDATE`):**
   - Guarantees strict serialization for overlapping seat requests.
   - **Canonical Lock Ordering:** Always sort `seat_id`s ascending before locking to prevent deadlocks (`40P01`).
   - **Bounded Wait:** Set `SET LOCAL lock_timeout = '2000ms'` inside reservation transactions so extreme contention fails fast with `409 Conflict` / `503 Service Unavailable` rather than exhausting the connection pool.
2. **Optimistic Version Guard (`version` column):**
   - `show_seats.version` increments on every state transition. Confirmation (`ConfirmSeats`) verifies `booking_id = $1 AND status = 'RESERVED'` atomically.
3. **Worker Concurrency (`SKIP LOCKED`):**
   - Both the **Outbox Relay** and **Expiration Sweeper** use `FOR UPDATE SKIP LOCKED`, allowing multiple replicas to run concurrently without blocking each other or double-processing rows.

---

## 6. Failure Scenarios & Recovery Matrix

| Failure Scenario | System Behavior & Recovery |
| :--- | :--- |
| **Redis Down / Evicted** | Inventory falls back to PostgreSQL reads seamlessly. SSE real-time push degrades to client 5-second polling; zero double-booking risk. |
| **Kafka Broker Temporarily Unreachable** | State transitions still commit to PostgreSQL + `outbox_events`. Outbox Relay retries with exponential backoff until Kafka recovers; zero lost events. |
| **Booking Service Crashes Mid-Payment** | Payment Service still receives webhook, writes `PaymentSucceeded` to outbox. When Booking Service restarts, it consumes the event from Kafka and completes ticket generation. |
| **Mock Payment Gateway Timeout** | Payment stays `PROCESSING`. A Payment Reconciliation job queries gateway status for payments stuck > 60s, or the user retries with the same `Idempotency-Key`. |
| **Duplicate Webhook Delivery** | `payment.webhook_events` enforces `UNIQUE (provider_event_id)`. Duplicate deliveries return `200 OK` without re-triggering side effects. |
| **Database Deadlock (`40P01`)** | Prevented by canonical seat sorting; as defense-in-depth, `PgTransactionHelper` retries transient serialization/deadlock errors up to 3 times with jittered backoff. |
