# Database Schema: SeatWise (PostgreSQL 16)

**Version:** 1.0  
**Source of Truth Policy:** PostgreSQL is the authoritative store for all domain state, seat ownership, idempotency records, and transactional outbox events. All timestamps use `TIMESTAMPTZ` (UTC). All monetary amounts use `BIGINT` minor units (e.g., paise/cents).

---

## 1. Entity-Relationship (ER) Diagram

```mermaid
erDiagram
    USERS ||--o{ REFRESH_TOKENS : "has"
    USERS ||--o{ BOOKINGS : "places"
    USERS ||--o{ WAITLIST_ENTRIES : "joins"
    USERS ||--o{ NOTIFICATIONS : "receives"

    VENUES ||--o{ AUDITORIUMS : "contains"
    AUDITORIUMS ||--o{ SEATS : "defines"
    AUDITORIUMS ||--o{ SHOWS : "hosts"
    EVENTS ||--o{ SHOWS : "scheduled_as"

    SHOWS ||--o{ SHOW_SEATS : "materializes"
    SEATS ||--o{ SHOW_SEATS : "instantiated_as"
    SHOWS ||--o{ WAITLIST_ENTRIES : "has_queue"

    BOOKINGS ||--o{ BOOKING_ITEMS : "contains"
    BOOKINGS ||--o{ TICKETS : "generates"
    BOOKINGS ||--o{ PAYMENTS : "paid_by"
    PAYMENTS ||--o{ REFUNDS : "refunded_by"
```

---

## 2. Schema-Per-Domain DDL

### 2.1 `auth` Schema
```sql
CREATE SCHEMA IF NOT EXISTS auth;

CREATE TABLE auth.users (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    email           TEXT NOT NULL UNIQUE,
    password_hash   TEXT NOT NULL,
    full_name       TEXT NOT NULL,
    role            TEXT NOT NULL CHECK (role IN ('CUSTOMER', 'ORGANIZER', 'ADMIN')),
    is_active       BOOLEAN NOT NULL DEFAULT TRUE,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE auth.refresh_tokens (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id         UUID NOT NULL REFERENCES auth.users(id) ON DELETE CASCADE,
    token_hash      TEXT NOT NULL UNIQUE,
    expires_at      TIMESTAMPTZ NOT NULL,
    revoked_at      TIMESTAMPTZ,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX idx_refresh_tokens_user ON auth.refresh_tokens(user_id) WHERE revoked_at IS NULL;
```

### 2.2 `catalog` Schema
```sql
CREATE SCHEMA IF NOT EXISTS catalog;

CREATE TABLE catalog.venues (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    organizer_id    UUID NOT NULL,
    name            TEXT NOT NULL,
    city            TEXT NOT NULL,
    address         TEXT NOT NULL,
    timezone        TEXT NOT NULL DEFAULT 'UTC',
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX idx_venues_city ON catalog.venues(city);

CREATE TABLE catalog.auditoriums (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    venue_id        UUID NOT NULL REFERENCES catalog.venues(id) ON DELETE CASCADE,
    name            TEXT NOT NULL,
    total_seats     INT NOT NULL CHECK (total_seats > 0),
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    UNIQUE (venue_id, name)
);

CREATE TABLE catalog.seats (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    auditorium_id   UUID NOT NULL REFERENCES catalog.auditoriums(id) ON DELETE CASCADE,
    section         TEXT NOT NULL, -- e.g. 'VIP', 'PREMIUM', 'REGULAR'
    row_label       TEXT NOT NULL,
    seat_number     INT NOT NULL,
    price_multiplier NUMERIC(4,2) NOT NULL DEFAULT 1.00,
    UNIQUE (auditorium_id, row_label, seat_number)
);

CREATE TABLE catalog.events (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    organizer_id    UUID NOT NULL,
    title           TEXT NOT NULL,
    category        TEXT NOT NULL, -- 'MOVIE', 'CONCERT', 'THEATER', 'SPORTS'
    description     TEXT NOT NULL,
    duration_mins   INT NOT NULL CHECK (duration_mins > 0),
    language        TEXT NOT NULL DEFAULT 'English',
    status          TEXT NOT NULL DEFAULT 'ACTIVE' CHECK (status IN ('DRAFT', 'ACTIVE', 'ARCHIVED')),
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX idx_events_category ON catalog.events(category) WHERE status = 'ACTIVE';

CREATE TABLE catalog.shows (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    event_id        UUID NOT NULL REFERENCES catalog.events(id),
    auditorium_id   UUID NOT NULL REFERENCES catalog.auditoriums(id),
    start_time      TIMESTAMPTZ NOT NULL,
    end_time        TIMESTAMPTZ NOT NULL,
    base_price_minor BIGINT NOT NULL CHECK (base_price_minor > 0),
    currency        CHAR(3) NOT NULL DEFAULT 'INR',
    status          TEXT NOT NULL DEFAULT 'DRAFT' CHECK (status IN ('DRAFT', 'PUBLISHED', 'CANCELLED', 'COMPLETED')),
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    CHECK (end_time > start_time)
);
CREATE INDEX idx_shows_event_time ON catalog.shows(event_id, start_time) WHERE status = 'PUBLISHED';
```

### 2.3 `inventory` Schema (Source of Truth for Seat Ownership)
```sql
CREATE SCHEMA IF NOT EXISTS inventory;

CREATE TABLE inventory.show_seats (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    show_id         UUID NOT NULL,
    seat_id         UUID NOT NULL,
    section         TEXT NOT NULL,
    row_label       TEXT NOT NULL,
    seat_number     INT NOT NULL,
    price_minor     BIGINT NOT NULL CHECK (price_minor > 0),
    currency        CHAR(3) NOT NULL DEFAULT 'INR',
    status          TEXT NOT NULL DEFAULT 'AVAILABLE'
                    CHECK (status IN ('AVAILABLE', 'RESERVED', 'BOOKED', 'BLOCKED')),
    booking_id      UUID,
    reserved_until  TIMESTAMPTZ,
    version         INT NOT NULL DEFAULT 1,
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    UNIQUE (show_id, seat_id)
);

-- Fast seat-map reads
CREATE INDEX idx_show_seats_show ON inventory.show_seats(show_id, row_label, seat_number);
-- Fast expiration sweeper scan
CREATE INDEX idx_show_seats_expired ON inventory.show_seats(reserved_until)
    WHERE status = 'RESERVED';

CREATE TABLE inventory.waitlist_entries (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    show_id         UUID NOT NULL,
    user_id         UUID NOT NULL,
    desired_seats   INT NOT NULL CHECK (desired_seats BETWEEN 1 AND 10),
    status          TEXT NOT NULL DEFAULT 'WAITING'
                    CHECK (status IN ('WAITING', 'NOTIFIED', 'FULFILLED', 'CANCELLED')),
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    notified_at     TIMESTAMPTZ,
    UNIQUE (show_id, user_id, status)
);
CREATE INDEX idx_waitlist_fifo ON inventory.waitlist_entries(show_id, created_at ASC)
    WHERE status = 'WAITING';
```

### 2.4 `booking` Schema
```sql
CREATE SCHEMA IF NOT EXISTS booking;

CREATE TABLE booking.bookings (
    id                  UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id             UUID NOT NULL,
    show_id             UUID NOT NULL,
    status              TEXT NOT NULL CHECK (status IN (
                            'PENDING_PAYMENT', 'CONFIRMED', 'EXPIRED',
                            'CANCELLED', 'CONFLICT_REFUNDED', 'COMPLETED'
                        )),
    total_amount_minor  BIGINT NOT NULL CHECK (total_amount_minor > 0),
    currency            CHAR(3) NOT NULL DEFAULT 'INR',
    seat_count          INT NOT NULL CHECK (seat_count BETWEEN 1 AND 10),
    expires_at          TIMESTAMPTZ NOT NULL,
    confirmed_at        TIMESTAMPTZ,
    cancelled_at        TIMESTAMPTZ,
    created_at          TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at          TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX idx_bookings_user ON booking.bookings(user_id, created_at DESC);
CREATE INDEX idx_bookings_show_status ON booking.bookings(show_id, status);

CREATE TABLE booking.booking_items (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    booking_id      UUID NOT NULL REFERENCES booking.bookings(id) ON DELETE CASCADE,
    seat_id         UUID NOT NULL,
    seat_label      TEXT NOT NULL, -- e.g. 'VIP-A-12'
    price_minor     BIGINT NOT NULL,
    UNIQUE (booking_id, seat_id)
);

CREATE TABLE booking.tickets (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    booking_id      UUID NOT NULL REFERENCES booking.bookings(id),
    ticket_code     TEXT NOT NULL UNIQUE,
    qr_payload      TEXT NOT NULL, -- HMAC-signed JSON payload
    issued_at       TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
```

### 2.5 `payment` Schema
```sql
CREATE SCHEMA IF NOT EXISTS payment;

CREATE TABLE payment.payments (
    id                  UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    booking_id          UUID NOT NULL,
    user_id             UUID NOT NULL,
    amount_minor        BIGINT NOT NULL CHECK (amount_minor > 0),
    currency            CHAR(3) NOT NULL DEFAULT 'INR',
    status              TEXT NOT NULL CHECK (status IN (
                            'INITIATED', 'PROCESSING', 'SUCCEEDED',
                            'FAILED', 'REFUND_PENDING', 'REFUNDED'
                        )),
    provider_tx_id      TEXT UNIQUE,
    failure_reason      TEXT,
    created_at          TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at          TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX idx_payments_booking ON payment.payments(booking_id);

CREATE TABLE payment.refunds (
    id                  UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    payment_id          UUID NOT NULL REFERENCES payment.payments(id),
    amount_minor        BIGINT NOT NULL CHECK (amount_minor > 0),
    reason              TEXT NOT NULL,
    status              TEXT NOT NULL CHECK (status IN ('PENDING', 'SUCCEEDED', 'FAILED')),
    provider_refund_id  TEXT UNIQUE,
    created_at          TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE payment.webhook_events (
    id                  UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    provider_event_id   TEXT NOT NULL UNIQUE,
    event_type          TEXT NOT NULL,
    payload             JSONB NOT NULL,
    processed_at        TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
```

### 2.6 `notification` Schema & Shared Infrastructure Tables
```sql
CREATE SCHEMA IF NOT EXISTS notification;

CREATE TABLE notification.notifications (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id         UUID NOT NULL,
    channel         TEXT NOT NULL CHECK (channel IN ('EMAIL_SIM', 'IN_APP')),
    event_type      TEXT NOT NULL,
    subject         TEXT NOT NULL,
    body            TEXT NOT NULL,
    status          TEXT NOT NULL DEFAULT 'SENT' CHECK (status IN ('PENDING', 'SENT', 'FAILED')),
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX idx_notifications_user ON notification.notifications(user_id, created_at DESC);

CREATE TABLE notification.processed_events (
    event_id        UUID PRIMARY KEY,
    consumer_group  TEXT NOT NULL,
    processed_at    TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
```

Each owning service schema (`inventory`, `booking`, `payment`) also contains two standardized infrastructure tables:
```sql
-- Transactional Outbox (per owning schema)
CREATE TABLE <schema>.outbox_events (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    aggregate_type  TEXT NOT NULL,
    aggregate_id    UUID NOT NULL,
    event_type      TEXT NOT NULL,
    payload         JSONB NOT NULL,
    trace_parent    TEXT,
    status          TEXT NOT NULL DEFAULT 'PENDING' CHECK (status IN ('PENDING', 'PUBLISHED', 'FAILED_DLQ')),
    retry_count     INT NOT NULL DEFAULT 0,
    next_retry_at   TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    published_at    TIMESTAMPTZ
);
CREATE INDEX idx_outbox_pending ON <schema>.outbox_events(next_retry_at, created_at)
    WHERE status = 'PENDING';

-- Idempotency Keys (booking & payment schemas)
CREATE TABLE <schema>.idempotency_keys (
    idempotency_key TEXT NOT NULL,
    scope           TEXT NOT NULL,
    request_hash    TEXT NOT NULL,
    status          TEXT NOT NULL CHECK (status IN ('IN_PROGRESS', 'COMPLETED')),
    response_code   INT,
    response_body   JSONB,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    expires_at      TIMESTAMPTZ NOT NULL DEFAULT (NOW() + INTERVAL '24 hours'),
    PRIMARY KEY (idempotency_key, scope)
);
```
