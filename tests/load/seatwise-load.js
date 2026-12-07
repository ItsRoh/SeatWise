import http from 'k6/http';
import { check, sleep } from 'k6';

const BASE_URL = __ENV.SEATWISE_BASE_URL || 'http://localhost:80/api/v1';
const PROFILE = __ENV.LOAD_PROFILE || 'smoke';

const PROFILES = {
  smoke: { vus: 5, duration: '30s' },
  stress: { vus: 100, duration: '2m' },
  spike: { vus: 500, duration: '1m' },
};

export const options = {
  vus: (PROFILES[PROFILE] || PROFILES.smoke).vus,
  duration: (PROFILES[PROFILE] || PROFILES.smoke).duration,
  thresholds: {
    http_req_failed: ['rate<0.02'],
    http_req_duration: ['p(95)<250', 'p(99)<500'],
  },
};

export default function () {
  // 1. Event discovery
  const eventsRes = http.get(`${BASE_URL}/events?page=1&limit=20`);
  check(eventsRes, { 'events status 200': (r) => r.status === 200 });

  // 2. Seat availability
  const showId = __ENV.SHOW_ID || 'ffffffff-ffff-ffff-ffff-ffffffffffff';
  const seatsRes = http.get(`${BASE_URL}/shows/${showId}/seats`);
  check(seatsRes, { 'seats status 200': (r) => r.status === 200 });

  // 3. Authenticated booking creation, payment, and booking history (when TOKEN provided)
  if (__ENV.AUTH_TOKEN) {
    const headers = {
      'Content-Type': 'application/json',
      Authorization: `Bearer ${__ENV.AUTH_TOKEN}`,
      'Idempotency-Key': `k6-${__VU}-${__ITER}`,
    };

    const bookRes = http.post(
      `${BASE_URL}/bookings`,
      JSON.stringify({
        show_id: showId,
        seat_ids: [__ENV.SEAT_ID || '11111111-1111-1111-1111-111111111101'],
      }),
      { headers }
    );
    check(bookRes, {
      'booking 201 or 409 conflict': (r) => r.status === 201 || r.status === 409,
    });

    if (bookRes.status === 201) {
      const bookingId = bookRes.json('id');
      const payRes = http.post(
        `${BASE_URL}/payments`,
        JSON.stringify({ booking_id: bookingId, method: 'UPI' }),
        { headers }
      );
      check(payRes, { 'payment 201': (r) => r.status === 201 });
    }

    const histRes = http.get(`${BASE_URL}/users/me/bookings?page=1&limit=10`, { headers });
    check(histRes, { 'history 200': (r) => r.status === 200 });
  }

  sleep(0.5);
}
