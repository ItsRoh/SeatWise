# Product Requirements Document (PRD): SeatWise

**Version:** 1.0  
**Status:** Architecture Review  
**Owner:** Principal Software Architect & Senior C++ Backend Engineer  

---

## 1. Executive Summary

**SeatWise** is a production-oriented, distributed ticket booking and reservation platform inspired by BookMyShow. While delivering a complete, responsive user experience for customers, event organizers, and platform administrators, SeatWise's primary engineering objective is to demonstrate **advanced Low-Level Design (LLD)**, **High-Level Design (HLD)**, **high-concurrency seat locking**, **transactional consistency**, and **distributed systems resilience** using a modern **C++20 / Drogon** backend and **React / TypeScript** frontend.

---

## 2. Goals & Non-Goals

### 2.1 Goals
- **Zero Double Booking:** Guarantee strict single-ownership of seats under high concurrent contention, with **PostgreSQL** as the authoritative source of truth.
- **Modular-to-Distributed Evolution:** Start as a cleanly bounded C++20 **Modular Monolith** with explicit domain interfaces, evolving seamlessly into **6 independently deployable microservices** communicating via **gRPC** and **Apache Kafka**.
- **Production-Grade Resilience:** Implement idempotent APIs, idempotent payment webhooks, transactional outbox event publishing, 5-minute reservation TTLs with automatic expiration recovery, and graceful degradation.
- **Full Observability:** Instrument all services with OpenTelemetry traces, Prometheus metrics, structured JSON logs, and Grafana dashboards.

### 2.2 Non-Goals
- Integration with live third-party payment processors (Stripe/Razorpay) or real SMTP providers (simulated via deterministic mock gateways and notification sinks).
- Dynamic surge pricing or secondary ticket resale marketplace in v1.0.
- Native mobile applications (responsive web UI via React + Vite).

---

## 3. User Personas & Role-Based Access Control (RBAC)

| Role | Description | Key Capabilities |
| :--- | :--- | :--- |
| **Customer** | End-user purchasing event tickets | Browse events/shows, view live seat maps, reserve seats (5-min hold), pay & download tickets, join waiting lists, cancel bookings, view booking history. |
| **Organizer** | Event creator & venue manager | Create/manage venues, auditoriums, seat layouts, events, and shows; view real-time occupancy and revenue analytics dashboard. |
| **Admin** | Platform operator & SRE | Manage users/organizers, moderate events, monitor system health, inspect outbox/DLQ/audit logs, trigger manual reconciliation. |

---

## 4. Functional Requirements

### 4.1 Authentication & Authorization (`FR-AUTH`)
- **FR-AUTH-01:** Users can register with email, password (Argon2id hashed), and full name; default role is `CUSTOMER` (Organizers/Admins provisioned or promoted by Admin).
- **FR-AUTH-02:** Login issues short-lived **JWT Access Tokens** (15 min) and rotating **Refresh Tokens** (7 days, stored hashed in DB / revocable).
- **FR-AUTH-03:** Role-based middleware enforces `CUSTOMER`, `ORGANIZER`, and `ADMIN` permissions on every REST and gRPC endpoint.

### 4.2 Event, Venue & Auditorium Management (`FR-CAT`)
- **FR-CAT-01:** Organizers can create **Venues** (name, city, address, timezone) and **Auditoriums** belonging to a venue.
- **FR-CAT-02:** Organizers define **Seat Layouts** per auditorium (sections/tiers such as `VIP`, `PREMIUM`, `REGULAR`, rows, seat numbers, and base price multipliers).
- **FR-CAT-03:** Organizers create **Events** (title, category, description, duration, metadata) and schedule **Shows** (event + auditorium + start/end time + base pricing).
- **FR-CAT-04:** Publishing a show materializes `show_seats` inventory rows for every seat in the auditorium.
- **FR-CAT-05:** Customers can search/filter events by city, category, date, and keyword.

### 4.3 Real-Time Seat Availability & Reservation (`FR-INV` / `FR-BOOK`)
- **FR-INV-01:** Customers view a real-time interactive seat map showing `AVAILABLE`, `RESERVED`, `BOOKED`, and `BLOCKED` states.
- **FR-INV-02:** Real-time seat state changes are pushed to active clients via **Server-Sent Events (SSE)** (backed by Redis Pub/Sub) with polling fallback.
- **FR-BOOK-01:** Customers can select **1 to 10 seats** in a single atomic reservation request. If any requested seat is unavailable, the entire request fails cleanly (all-or-nothing).
- **FR-BOOK-02:** A successful reservation locks the seats for **5 minutes (300 seconds)** (`status = RESERVED`, `reserved_until = now() + 5m`).
- **FR-BOOK-03:** Expired reservations are automatically released by:
  1. A **background expiration sweeper** running periodically (every 5–10 seconds) in the Inventory/Booking domain.
  2. **Lazy expiration checks** during seat-read and lock-acquisition queries (`reserved_until < now()`).

### 4.4 Payment Processing & Ticket Generation (`FR-PAY` / `FR-TKT`)
- **FR-PAY-01:** Customers initiate payment for an active `PENDING_PAYMENT` booking using an `Idempotency-Key`.
- **FR-PAY-02:** A **Mock Payment Gateway** simulates asynchronous payment outcomes (`SUCCEEDED`, `FAILED`, `TIMEOUT`, `DELAYED_WEBHOOK`) and dispatches signed webhooks to SeatWise.
- **FR-PAY-03:** Retrying a payment request with the same `Idempotency-Key` returns the cached payment intent/result without creating duplicate charges.
- **FR-PAY-04:** Upon payment confirmation, the Booking Service transitions the booking to `CONFIRMED`, Inventory marks seats `BOOKED`, and signed **Ticket payloads** (with unique ticket codes & QR data) are generated.

### 4.5 Cancellation & Refund Simulation (`FR-CAN`)
- **FR-CAN-01:** Customers can cancel a `CONFIRMED` booking before the show cutoff window (e.g., 2 hours prior to showtime).
- **FR-CAN-02:** Cancellation releases the seats back to `AVAILABLE`, transitions the booking to `CANCELLED`, and triggers an asynchronous refund simulation in the Payment Service.

### 4.6 Waiting List (`FR-WAIT`)
- **FR-WAIT-01:** When a show has zero available seats (all `RESERVED` or `BOOKED`), customers can join a **FIFO Waiting List** for that show (specifying desired seat count).
- **FR-WAIT-02:** When seats are released (via cancellation or reservation expiration), the Inventory/Notification pipeline notifies the next eligible waitlisted user(s).

### 4.7 Notifications & History (`FR-NOTIF` / `FR-HIST`)
- **FR-NOTIF-01:** Simulated email/in-app notifications are triggered asynchronously via Kafka for: reservation created, booking confirmed (with ticket summary), payment failed, booking cancelled/refunded, and waitlist seat available.
- **FR-HIST-01:** Customers can view their complete booking history with statuses, seat details, payment receipts, and tickets.

### 4.8 Dashboards (`FR-DASH`)
- **FR-DASH-01 (Organizer):** Revenue over time, ticket sales by show/tier, occupancy percentage, cancellation rate, and waitlist demand.
- **FR-DASH-02 (Admin):** Active bookings/reservations, P95/P99 latency, DB lock contention metrics, Kafka consumer lag, outbox backlog, and failed webhook/DLQ inspection.

---

## 5. Non-Functional Requirements

| Category | Target / Requirement |
| :--- | :--- |
| **Correctness** | 0% double-booking rate under concurrent bursts (verified via multi-threaded integration tests). |
| **Latency** | Seat map read (cached): `< 50 ms` P95; Seat reservation write: `< 150 ms` P95 under normal load. |
| **Throughput** | Support 500+ concurrent reservation attempts on a single hot show without deadlocks or crashes. |
| **Availability** | Graceful degradation if Redis or Kafka is temporarily unavailable (PostgreSQL remains authoritative). |
| **Idempotency** | All state-mutating booking, payment, cancellation, and webhook endpoints support idempotency keys. |
| **Observability** | 100% of HTTP/gRPC requests carry `X-Request-Id` and W3C `traceparent` propagated into logs and Kafka headers. |
| **Security** | Argon2id password hashing, JWT signature verification, SQL injection prevention via parameterized queries, Nginx rate limiting. |

---

## 6. Key Engineering Assumptions

1. **Clock Synchronization:** All backend containers run in UTC (`TIMESTAMPTZ` in PostgreSQL). Expiration comparisons use PostgreSQL `NOW()` rather than application server clocks to eliminate clock-skew bugs.
2. **Seat Selection Limit:** A single booking is capped at 10 seats to bound row-lock duration and prevent lock-hoarding attacks.
3. **Mock Payment Gateway:** Runs as a dedicated module/container simulating network latency, random/configurable failures, and webhook retries with HMAC-SHA256 signatures.
4. **Single Currency:** Amounts are stored in minor units (`BIGINT` cents/paise, e.g., `amount_minor`) with an ISO currency code (`INR` or `USD`) to avoid floating-point rounding errors.
5. **Modular Monolith First:** Phase 1–4 builds all 6 domains as decoupled C++20 CMake static libraries inside one Drogon executable, communicating through pure virtual C++ interfaces (`IInventoryClient`, `IPaymentClient`) that are later swapped for gRPC stubs in Phase 5.
