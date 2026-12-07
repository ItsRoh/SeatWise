# Microservices Migration Plan: SeatWise

**Phase:** Modular Monolith → Distributed Microservices  
**Status:** Implemented (`services/*`, `infrastructure/docker/docker-compose.microservices.yml`)

---

## 1. Existing Domain Boundary Analysis

The modular monolith (`apps/backend/`) already enforces strict compile-time and schema-level isolation:
- `seatwise_domain`: Pure C++20 entities, value objects, State/Strategy/Observer/Facade patterns, and `BookingSagaOrchestrator`.
- `seatwise_auth`: Password hashing, HS256 JWT, RBAC policy, refresh token rotation.
- `seatwise_messaging`: Versioned event envelopes, `OutboxRelay`, `ReliableConsumerDispatcher`, `NotificationWorker`, `AnalyticsConsumer`.
- `seatwise_infra_pg` / `seatwise_infra_redis` / `seatwise_infra_kafka`: Database, cache, and broker adapters.

Each domain already owns a dedicated PostgreSQL schema (`auth`, `catalog`, `inventory`, `booking`, `payment`, `messaging`). No cross-schema SQL joins exist in repository implementations.

---

## 2. Target Service Extraction Matrix

| Service | Port (HTTP / gRPC) | Owned PG Schema | External REST Routes | Internal gRPC / Kafka |
| :--- | :--- | :--- | :--- | :--- |
| **auth-service** | `8081` / — | `auth` | `/api/v1/auth/*`, `/health` | Produces: `UserRegistered` |
| **catalog-service** | `8082` / `9082` | `catalog` | `/api/v1/events*`, `/api/v1/shows`, `/health` | gRPC Server: `CatalogService` |
| **inventory-service** | `8083` / `9083` | `inventory` | `/api/v1/shows/{id}/seats`, `/health` | gRPC Server: `InventoryService`<br>Produces: `SeatsHeld`, `ReservationExpired` |
| **booking-service** | `8084` / — | `booking` | `/api/v1/bookings*`, `/api/v1/users/me/bookings`, `/health` | gRPC Client -> Inventory, Payment<br>Produces: `BookingCreated`, `BookingConfirmed`, `BookingCancelled` |
| **payment-service** | `8085` / `9085` | `payment` | `/api/v1/payments*`, `/api/v1/webhooks/*`, `/health` | gRPC Server: `PaymentService`<br>Produces: `PaymentSucceeded`, `PaymentFailed`, `RefundCompleted` |
| **notification-service** | `8086` / — | `notification` | `/health` | Kafka Consumer (`seatwise.booking.events`, `seatwise.payment.events`, `seatwise.inventory.events`) |

---

## 3. Migration Sequence (Zero-Breakage)

1. **Freeze Internal Contracts:** Define `shared/proto/inventory.proto`, `payment.proto`, `catalog.proto` and `shared/events/schemas.json`.
2. **Extract Service Binaries:** Wrap each domain library into an independent executable under `services/<name>/` with its own `CMakeLists.txt`, `Dockerfile`, health endpoint, and unit tests.
3. **Switch Gateway Routing:** Route `/api/v1/*` at Nginx (`infrastructure/nginx/nginx.microservices.conf`) to the 5 HTTP-facing services with rate limiting, size limits, and timeouts.
4. **Independent Restartability:** Each service connects to PostgreSQL/Redis/Kafka independently; `OutboxRelay` and `ReliableConsumerDispatcher` ensure at-least-once delivery across restarts without losing in-flight bookings.
