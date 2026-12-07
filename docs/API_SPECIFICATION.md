# API Specification: SeatWise

**Version:** 1.0  
**Base URL:** `/api/v1`  
**Content-Type:** `application/json` (except SSE `text/event-stream`)

---

## 1. Common Headers & Error Envelope

### Standard Headers
- `Authorization: Bearer <jwt_access_token>` (required for protected routes)
- `Idempotency-Key: <uuid-v4>` (required on `POST /bookings/reserve`, `POST /bookings/{id}/pay`, `POST /bookings/{id}/cancel`)
- `X-Request-Id: <uuid-v4>` (propagated end-to-end; generated at Nginx if absent)

### Standard Error Response
```json
{
  "error": {
    "code": "SEAT_UNAVAILABLE",
    "message": "One or more requested seats are no longer available.",
    "trace_id": "4bf92f3577b34da6a3ce929d0e0e4736",
    "details": {
      "conflicting_seat_ids": ["8b2e..."]
    }
  }
}
```

---

## 2. REST API Endpoints

### 2.1 Auth (`/api/v1/auth`)
| Method | Path | Auth | Description |
| :--- | :--- | :--- | :--- |
| `POST` | `/auth/register` | Public | Register a new `CUSTOMER` account |
| `POST` | `/auth/login` | Public | Authenticate & issue JWT + Refresh Token |
| `POST` | `/auth/refresh` | Public | Rotate refresh token & issue new access token |
| `POST` | `/auth/logout` | Bearer | Revoke active refresh token |
| `GET` | `/auth/me` | Bearer | Get current user profile & role |

### 2.2 Event Catalog (`/api/v1/venues`, `/api/v1/events`, `/api/v1/shows`)
| Method | Path | Role | Description |
| :--- | :--- | :--- | :--- |
| `POST` | `/venues` | `ORGANIZER` | Create a venue |
| `POST` | `/venues/{venueId}/auditoriums` | `ORGANIZER` | Create auditorium + seat layout matrix |
| `POST` | `/events` | `ORGANIZER` | Create an event |
| `GET` | `/events` | Public | Search/filter active events (`city`, `category`, `q`, `page`, `limit`) |
| `GET` | `/events/{eventId}` | Public | Event details + upcoming published shows |
| `POST` | `/shows` | `ORGANIZER` | Schedule a show (in `DRAFT` state) |
| `POST` | `/shows/{showId}/publish` | `ORGANIZER` | Publish show & materialize `inventory.show_seats` |

### 2.3 Inventory & Waitlist (`/api/v1/shows/{showId}`)
| Method | Path | Role | Description |
| :--- | :--- | :--- | :--- |
| `GET` | `/shows/{showId}/seats` | Public | Fetch current seat map (Redis cached, PG fallback) |
| `GET` | `/shows/{showId}/stream` | Public | SSE stream of real-time seat status deltas |
| `POST` | `/shows/{showId}/waitlist` | `CUSTOMER` | Join FIFO waiting list when no seats are available |
| `DELETE` | `/shows/{showId}/waitlist` | `CUSTOMER` | Leave waiting list |

### 2.4 Bookings & Tickets (`/api/v1/bookings`)
| Method | Path | Role | Description |
| :--- | :--- | :--- | :--- |
| `POST` | `/bookings/reserve` | `CUSTOMER` | Atomically reserve 1–10 seats for 5 minutes (`Idempotency-Key` required) |
| `GET` | `/bookings` | `CUSTOMER` | List authenticated user's booking history |
| `GET` | `/bookings/{bookingId}` | `CUSTOMER` | Get booking details, status, countdown, & tickets |
| `POST` | `/bookings/{bookingId}/pay` | `CUSTOMER` | Initiate payment for `PENDING_PAYMENT` booking (`Idempotency-Key` required) |
| `POST` | `/bookings/{bookingId}/cancel` | `CUSTOMER` | Cancel booking & trigger seat release + refund |

#### Example: `POST /api/v1/bookings/reserve`
**Request:**
```json
{
  "show_id": "c7a1f432-89b1-4b2c-9d1a-123456789abc",
  "seat_ids": [
    "11111111-1111-1111-1111-111111111111",
    "22222222-2222-2222-2222-222222222222"
  ]
}
```
**Response (`201 Created`):**
```json
{
  "booking_id": "9f8e7d6c-5b4a-3210-fedc-ba9876543210",
  "status": "PENDING_PAYMENT",
  "expires_at": "2026-12-06T14:35:00Z",
  "total_amount_minor": 120000,
  "currency": "INR",
  "items": [
    { "seat_id": "11111111-...", "seat_label": "VIP-A-1", "price_minor": 60000 },
    { "seat_id": "22222222-...", "seat_label": "VIP-A-2", "price_minor": 60000 }
  ]
}
```
**Conflict Response (`409 Conflict`):** Returns `code: "SEAT_UNAVAILABLE"` with `conflicting_seat_ids`.

### 2.5 Payments & Webhooks (`/api/v1/payments`, `/api/v1/webhooks`)
| Method | Path | Auth | Description |
| :--- | :--- | :--- | :--- |
| `GET` | `/payments/{paymentId}` | `CUSTOMER` | Poll payment status |
| `POST` | `/webhooks/mock-gw` | HMAC-SHA256 | Receive signed Mock Payment Gateway events (`payment.succeeded`, `payment.failed`, `refund.succeeded`) |

### 2.6 Notifications & Dashboards
| Method | Path | Role | Description |
| :--- | :--- | :--- | :--- |
| `GET` | `/notifications` | `CUSTOMER` | List simulated email/in-app notifications |
| `GET` | `/analytics/organizer/summary` | `ORGANIZER` | Revenue, occupancy, cancellations, & waitlist metrics |
| `GET` | `/admin/monitoring/overview` | `ADMIN` | Service health, outbox backlog, DLQ count, active holds |
| `GET` | `/admin/outbox/dlq` | `ADMIN` | Inspect failed outbox events |

---

## 3. Internal gRPC Contracts (`proto/`)

### `inventory.proto`
```protobuf
syntax = "proto3";
package seatwise.inventory.v1;

service InventoryService {
  rpc ReserveSeats(ReserveSeatsRequest) returns (ReserveSeatsResponse);
  rpc ConfirmSeats(ConfirmSeatsRequest) returns (ConfirmSeatsResponse);
  rpc ReleaseSeats(ReleaseSeatsRequest) returns (ReleaseSeatsResponse);
}

message ReserveSeatsRequest {
  string show_id = 1;
  string booking_id = 2;
  repeated string seat_ids = 3;
  int32 ttl_seconds = 4;
}

message ReservedSeatItem {
  string seat_id = 1;
  string seat_label = 2;
  int64 price_minor = 3;
}

message ReserveSeatsResponse {
  bool success = 1;
  string error_code = 2;
  repeated string conflicting_seat_ids = 3;
  repeated ReservedSeatItem items = 4;
  int64 total_amount_minor = 5;
  string currency = 6;
  string expires_at_iso = 7;
}
```

### `payment.proto`
```protobuf
syntax = "proto3";
package seatwise.payment.v1;

service PaymentService {
  rpc CreatePaymentIntent(CreatePaymentIntentRequest) returns (CreatePaymentIntentResponse);
  rpc InitiateRefund(InitiateRefundRequest) returns (InitiateRefundResponse);
}
```

---

## 4. Kafka Event Contracts

All Kafka messages use a standard envelope:
```json
{
  "event_id": "uuid-v4",
  "event_type": "PaymentSucceeded",
  "aggregate_type": "Payment",
  "aggregate_id": "payment-uuid",
  "occurred_at": "2026-12-06T14:31:12Z",
  "trace_parent": "00-4bf92f3577b34da6a3ce929d0e0e4736-00f067aa0ba902b7-01",
  "payload": {
    "payment_id": "...",
    "booking_id": "...",
    "amount_minor": 120000,
    "currency": "INR"
  }
}
```

| Topic | Events | Primary Consumers |
| :--- | :--- | :--- |
| `seatwise.inventory.events` | `SeatsReserved`, `SeatsBooked`, `SeatsReleased` | Notification Service (Waitlist), Analytics |
| `seatwise.booking.events` | `BookingCreated`, `BookingConfirmed`, `BookingCancelled`, `BookingExpired`, `BookingConflictRefunded` | Notification Service, Analytics |
| `seatwise.payment.events` | `PaymentSucceeded`, `PaymentFailed`, `RefundCompleted` | Booking Service (Saga), Notification Service |
