# Architectural Trade-Offs: SeatWise

| Decision | Chosen Approach | Alternative Rejected | Trade-Off & Rationale |
| :--- | :--- | :--- | :--- |
| **Seat Locking** | PostgreSQL ACID `UPDATE ... WHERE` + canonical `seat_id` sort | Redis Redlock as sole lock | Slightly higher write latency (~5–15ms vs ~1ms), but **100% immune** to Redis failover/eviction double-booking. |
| **Architecture Evolution** | Modular Monolith (`apps/backend`) → Microservices (`services/*`) | 6 Microservices from Day 1 | Avoided premature distributed debugging while enforcing clean CMake & schema boundaries from the start. |
| **Booking Coordination** | Orchestrated Saga (`BookingSagaOrchestrator`) | Pure Event Choreography | Centralizes complex timeout/compensation rules in one testable class, at the cost of coupling the orchestrator to Inventory/Payment contracts. |
| **Event Delivery** | Transactional Outbox + At-Least-Once + Inbox Dedup | Distributed 2PC (XA) | Avoids blocking 2PC coordinator locks across PostgreSQL and Kafka; requires idempotent consumers. |
| **Pricing & Gateways** | Strategy, Adapter, Factory patterns | Inline `if/else` | Minimal extra boilerplate (`IPricingStrategy`, `IPaymentGateway`) in exchange for runtime-swappable pricing and mock/live gateways. |
