-- =============================================================================
-- Idempotent Local Development Seed Data
-- =============================================================================

INSERT INTO auth.roles (id, name, description) VALUES
    (1, 'CUSTOMER', 'Standard ticket buyer'),
    (2, 'ORGANIZER', 'Event and venue manager'),
    (3, 'ADMIN', 'Platform administrator')
ON CONFLICT (name) DO NOTHING;

-- Password hashes below are placeholders for dev seed; register via /api/v1/auth/register for live logins.
INSERT INTO auth.users (id, email, password_hash, full_name, role_id) VALUES
    ('bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb', 'organizer@seatwise.local', '$argon2id$v=19$m=65536,t=3,p=1$devseed$placeholderhash', 'Grand Arena Organizer', 2),
    ('dddddddd-dddd-dddd-dddd-dddddddddddd', 'admin@seatwise.local', '$argon2id$v=19$m=65536,t=3,p=1$devseed$placeholderhash', 'SeatWise Admin', 3)
ON CONFLICT (email) DO NOTHING;

INSERT INTO catalog.venues (id, organizer_id, name, city, address, timezone)
VALUES (
    'aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa',
    'bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb',
    'Grand Arena',
    'Bengaluru',
    'MG Road, Bengaluru',
    'Asia/Kolkata'
)
ON CONFLICT (id) DO NOTHING;

INSERT INTO catalog.auditoriums (id, venue_id, name, total_seats)
VALUES (
    'cccccccc-cccc-cccc-cccc-cccccccccccc',
    'aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa',
    'Audi 1 (IMAX)',
    6
)
ON CONFLICT (id) DO NOTHING;

INSERT INTO catalog.seats (id, auditorium_id, section, row_label, seat_number, price_multiplier) VALUES
    ('11111111-1111-1111-1111-111111111101', 'cccccccc-cccc-cccc-cccc-cccccccccccc', 'VIP', 'A', 1, 1.50),
    ('11111111-1111-1111-1111-111111111102', 'cccccccc-cccc-cccc-cccc-cccccccccccc', 'VIP', 'A', 2, 1.50),
    ('11111111-1111-1111-1111-111111111103', 'cccccccc-cccc-cccc-cccc-cccccccccccc', 'PREMIUM', 'B', 1, 1.25),
    ('11111111-1111-1111-1111-111111111104', 'cccccccc-cccc-cccc-cccc-cccccccccccc', 'PREMIUM', 'B', 2, 1.25),
    ('11111111-1111-1111-1111-111111111105', 'cccccccc-cccc-cccc-cccc-cccccccccccc', 'REGULAR', 'C', 1, 1.00),
    ('11111111-1111-1111-1111-111111111106', 'cccccccc-cccc-cccc-cccc-cccccccccccc', 'REGULAR', 'C', 2, 1.00)
ON CONFLICT (id) DO NOTHING;

INSERT INTO catalog.events (id, organizer_id, title, category, description, duration_mins, language, status)
VALUES (
    'eeeeeeee-eeee-eeee-eeee-eeeeeeeeeeee',
    'bbbbbbbb-bbbb-bbbb-bbbb-bbbbbbbbbbbb',
    'Interstellar IMAX Experience',
    'MOVIE',
    'Special 70mm IMAX re-release.',
    169,
    'English',
    'ACTIVE'
)
ON CONFLICT (id) DO NOTHING;

INSERT INTO catalog.shows (id, event_id, auditorium_id, start_time, end_time, base_price_minor, currency, status)
VALUES (
    'ffffffff-ffff-ffff-ffff-ffffffffffff',
    'eeeeeeee-eeee-eeee-eeee-eeeeeeeeeeee',
    'cccccccc-cccc-cccc-cccc-cccccccccccc',
    NOW() + INTERVAL '24 hours',
    NOW() + INTERVAL '27 hours',
    40000,
    'INR',
    'PUBLISHED'
)
ON CONFLICT (id) DO NOTHING;

INSERT INTO inventory.show_seats (show_id, seat_id, section, row_label, seat_number, price_minor, currency, status)
SELECT
    'ffffffff-ffff-ffff-ffff-ffffffffffff',
    s.id,
    s.section,
    s.row_label,
    s.seat_number,
    ROUND(40000 * s.price_multiplier)::BIGINT,
    'INR',
    'AVAILABLE'
FROM catalog.seats s
WHERE s.auditorium_id = 'cccccccc-cccc-cccc-cccc-cccccccccccc'
ON CONFLICT (show_id, seat_id) DO NOTHING;
