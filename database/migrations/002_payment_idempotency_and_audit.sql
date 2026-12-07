-- =============================================================================
-- Migration 002: Payment Idempotency, Webhook Deduplication & Audit Trail
-- =============================================================================

-- Prevent duplicate active or succeeded payments for the same booking
CREATE UNIQUE INDEX IF NOT EXISTS uq_payments_active_booking
    ON payment.payments(booking_id)
    WHERE status IN ('INITIATED', 'PROCESSING', 'SUCCEEDED');

-- Idempotent webhook deduplication by provider_event_id
CREATE TABLE IF NOT EXISTS payment.webhook_events (
    id                  UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    provider_event_id   TEXT NOT NULL UNIQUE,
    event_type          TEXT NOT NULL,
    payload             JSONB NOT NULL,
    processed_at        TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

-- Immutable payment audit trail
CREATE TABLE IF NOT EXISTS payment.payment_audit_logs (
    id              UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    payment_id      UUID NOT NULL REFERENCES payment.payments(id) ON DELETE CASCADE,
    booking_id      UUID NOT NULL,
    from_status     TEXT,
    to_status       TEXT NOT NULL,
    actor           TEXT NOT NULL,
    reason          TEXT NOT NULL,
    created_at      TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX IF NOT EXISTS idx_payment_audit_payment
    ON payment.payment_audit_logs(payment_id, created_at ASC);
