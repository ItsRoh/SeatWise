-- =============================================================================
-- Migration 001: Initialize SeatWise Normalized Schemas & Core Tables
-- Authoritative Source of Truth: PostgreSQL 16 (UTC TIMESTAMPTZ, BIGINT minor)
-- =============================================================================

CREATE EXTENSION IF NOT EXISTS pgcrypto;

-- 1. Auth Schema (roles, users, refresh_tokens)
CREATE SCHEMA IF NOT EXISTS auth;

CREATE TABLE IF NOT EXISTS auth.roles (
    id          SMALLSERIAL PRIMARY KEY,
    name        TEXT NOT NULL UNIQUE CHECK (name IN ('CUSTOMER', 'ORGANIZER', 'ADMIN')),
    description TEXT NOT NULL,
    created_at  TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS auth.users (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    email           TEXT NOT NULL UNIQUE,
    password_hash   TEXT NOT NULL,
    full_name       TEXT NOT NULL,
    role_id         SMALLINT NOT NULL REFERENCES auth.roles(id),
    is_active       BOOLEAN NOT NULL DEFAULT TRUE,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX IF NOT EXISTS idx_users_role ON auth.users(role_id);

CREATE TABLE IF NOT EXISTS auth.refresh_tokens (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id         UUID NOT NULL REFERENCES auth.users(id) ON DELETE CASCADE,
    token_hash      TEXT NOT NULL UNIQUE,
    expires_at      TIMESTAMPTZ NOT NULL,
    revoked_at      TIMESTAMPTZ,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX IF NOT EXISTS idx_refresh_tokens_user
    ON auth.refresh_tokens(user_id) WHERE revoked_at IS NULL;

-- 2. Catalog Schema (venues, auditoriums, seats, events, shows)
CREATE SCHEMA IF NOT EXISTS catalog;

CREATE TABLE IF NOT EXISTS catalog.venues (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    organizer_id    UUID NOT NULL REFERENCES auth.users(id),
    name            TEXT NOT NULL,
    city            TEXT NOT NULL,
    address         TEXT NOT NULL,
    timezone        TEXT NOT NULL DEFAULT 'UTC',
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX IF NOT EXISTS idx_venues_city ON catalog.venues(city);

CREATE TABLE IF NOT EXISTS catalog.auditoriums (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    venue_id        UUID NOT NULL REFERENCES catalog.venues(id) ON DELETE CASCADE,
    name            TEXT NOT NULL,
    total_seats     INT NOT NULL CHECK (total_seats > 0),
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    UNIQUE (venue_id, name)
);

CREATE TABLE IF NOT EXISTS catalog.seats (
    id               UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    auditorium_id    UUID NOT NULL REFERENCES catalog.auditoriums(id) ON DELETE CASCADE,
    section          TEXT NOT NULL CHECK (section IN ('REGULAR', 'PREMIUM', 'VIP')),
    row_label        TEXT NOT NULL,
    seat_number      INT NOT NULL CHECK (seat_number > 0),
    price_multiplier NUMERIC(4,2) NOT NULL DEFAULT 1.00 CHECK (price_multiplier > 0),
    created_at       TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    UNIQUE (auditorium_id, row_label, seat_number)
);

CREATE TABLE IF NOT EXISTS catalog.events (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    organizer_id    UUID NOT NULL REFERENCES auth.users(id),
    title           TEXT NOT NULL,
    category        TEXT NOT NULL CHECK (category IN ('MOVIE', 'CONCERT', 'THEATER', 'SPORTS')),
    description     TEXT NOT NULL,
    duration_mins   INT NOT NULL CHECK (duration_mins > 0),
    language        TEXT NOT NULL DEFAULT 'English',
    status          TEXT NOT NULL DEFAULT 'ACTIVE' CHECK (status IN ('DRAFT', 'ACTIVE', 'ARCHIVED')),
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX IF NOT EXISTS idx_events_category
    ON catalog.events(category) WHERE status = 'ACTIVE';

CREATE TABLE IF NOT EXISTS catalog.shows (
    id               UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    event_id         UUID NOT NULL REFERENCES catalog.events(id),
    auditorium_id    UUID NOT NULL REFERENCES catalog.auditoriums(id),
    start_time       TIMESTAMPTZ NOT NULL,
    end_time         TIMESTAMPTZ NOT NULL,
    base_price_minor BIGINT NOT NULL CHECK (base_price_minor > 0),
    currency         CHAR(3) NOT NULL DEFAULT 'INR',
    status           TEXT NOT NULL DEFAULT 'DRAFT'
                     CHECK (status IN ('DRAFT', 'PUBLISHED', 'CANCELLED', 'COMPLETED')),
    created_at       TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at       TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    CHECK (end_time > start_time)
);
CREATE INDEX IF NOT EXISTS idx_shows_event_time
    ON catalog.shows(event_id, start_time) WHERE status = 'PUBLISHED';

-- 3. Inventory Schema (reservations, show_seats, waitlist)
CREATE SCHEMA IF NOT EXISTS inventory;

CREATE TABLE IF NOT EXISTS inventory.reservations (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    show_id         UUID NOT NULL REFERENCES catalog.shows(id),
    user_id         UUID NOT NULL REFERENCES auth.users(id),
    seat_count      INT NOT NULL CHECK (seat_count BETWEEN 1 AND 10),
    status          TEXT NOT NULL DEFAULT 'ACTIVE'
                    CHECK (status IN ('ACTIVE', 'CONFIRMED', 'EXPIRED', 'RELEASED')),
    expires_at      TIMESTAMPTZ NOT NULL,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX IF NOT EXISTS idx_reservations_active_exp
    ON inventory.reservations(expires_at) WHERE status = 'ACTIVE';

CREATE TABLE IF NOT EXISTS inventory.show_seats (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    show_id         UUID NOT NULL REFERENCES catalog.shows(id) ON DELETE CASCADE,
    seat_id         UUID NOT NULL REFERENCES catalog.seats(id),
    section         TEXT NOT NULL,
    row_label       TEXT NOT NULL,
    seat_number     INT NOT NULL,
    price_minor     BIGINT NOT NULL CHECK (price_minor > 0),
    currency        CHAR(3) NOT NULL DEFAULT 'INR',
    status          TEXT NOT NULL DEFAULT 'AVAILABLE'
                    CHECK (status IN ('AVAILABLE', 'RESERVED', 'BOOKED', 'BLOCKED')),
    reservation_id  UUID REFERENCES inventory.reservations(id),
    reserved_until  TIMESTAMPTZ,
    version         INT NOT NULL DEFAULT 1,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    UNIQUE (show_id, seat_id)
);
CREATE INDEX IF NOT EXISTS idx_show_seats_show
    ON inventory.show_seats(show_id, row_label, seat_number);
CREATE INDEX IF NOT EXISTS idx_show_seats_expired
    ON inventory.show_seats(reserved_until) WHERE status = 'RESERVED';

CREATE TABLE IF NOT EXISTS inventory.waitlist (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    show_id         UUID NOT NULL REFERENCES catalog.shows(id),
    user_id         UUID NOT NULL REFERENCES auth.users(id),
    desired_seats   INT NOT NULL CHECK (desired_seats BETWEEN 1 AND 10),
    status          TEXT NOT NULL DEFAULT 'WAITING'
                    CHECK (status IN ('WAITING', 'NOTIFIED', 'FULFILLED', 'CANCELLED')),
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    notified_at     TIMESTAMPTZ,
    UNIQUE (show_id, user_id, status)
);
CREATE INDEX IF NOT EXISTS idx_waitlist_fifo
    ON inventory.waitlist(show_id, created_at ASC) WHERE status = 'WAITING';

-- 4. Booking Schema (bookings, booking_items)
CREATE SCHEMA IF NOT EXISTS booking;

CREATE TABLE IF NOT EXISTS booking.bookings (
    id                  UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    user_id             UUID NOT NULL REFERENCES auth.users(id),
    show_id             UUID NOT NULL REFERENCES catalog.shows(id),
    reservation_id      UUID REFERENCES inventory.reservations(id),
    status              TEXT NOT NULL CHECK (status IN (
                            'CREATED', 'HELD', 'PAYMENT_PENDING', 'CONFIRMED',
                            'EXPIRED', 'PAYMENT_FAILED', 'CANCELLED',
                            'REFUND_PENDING', 'REFUNDED'
                        )),
    total_amount_minor  BIGINT NOT NULL CHECK (total_amount_minor > 0),
    currency            CHAR(3) NOT NULL DEFAULT 'INR',
    seat_count          INT NOT NULL CHECK (seat_count BETWEEN 1 AND 10),
    expires_at          TIMESTAMPTZ,
    confirmed_at        TIMESTAMPTZ,
    cancelled_at        TIMESTAMPTZ,
    created_at          TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at          TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX IF NOT EXISTS idx_bookings_user ON booking.bookings(user_id, created_at DESC);
CREATE INDEX IF NOT EXISTS idx_bookings_show_status ON booking.bookings(show_id, status);

CREATE TABLE IF NOT EXISTS booking.booking_items (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    booking_id      UUID NOT NULL REFERENCES booking.bookings(id) ON DELETE CASCADE,
    seat_id         UUID NOT NULL REFERENCES catalog.seats(id),
    seat_label      TEXT NOT NULL,
    price_minor     BIGINT NOT NULL CHECK (price_minor > 0),
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    UNIQUE (booking_id, seat_id)
);

-- 5. Payment Schema (payments, refunds)
CREATE SCHEMA IF NOT EXISTS payment;

CREATE TABLE IF NOT EXISTS payment.payments (
    id                  UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    booking_id          UUID NOT NULL REFERENCES booking.bookings(id),
    user_id             UUID NOT NULL REFERENCES auth.users(id),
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
CREATE INDEX IF NOT EXISTS idx_payments_booking ON payment.payments(booking_id);

CREATE TABLE IF NOT EXISTS payment.refunds (
    id                  UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    payment_id          UUID NOT NULL REFERENCES payment.payments(id),
    amount_minor        BIGINT NOT NULL CHECK (amount_minor > 0),
    reason              TEXT NOT NULL,
    status              TEXT NOT NULL CHECK (status IN ('PENDING', 'SUCCEEDED', 'FAILED')),
    provider_refund_id  TEXT UNIQUE,
    created_at          TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    updated_at          TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

-- 6. Shared Integration & Messaging Tables (idempotency_keys, outbox_events, inbox_events)
CREATE SCHEMA IF NOT EXISTS messaging;

CREATE TABLE IF NOT EXISTS messaging.idempotency_keys (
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

CREATE TABLE IF NOT EXISTS messaging.outbox_events (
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
CREATE INDEX IF NOT EXISTS idx_outbox_pending
    ON messaging.outbox_events(next_retry_at, created_at) WHERE status = 'PENDING';

CREATE TABLE IF NOT EXISTS messaging.inbox_events (
    event_id        UUID NOT NULL,
    consumer_group  TEXT NOT NULL,
    event_type      TEXT NOT NULL,
    processed_at    TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    PRIMARY KEY (event_id, consumer_group)
);
