# Failure Scenarios & Recovery Matrix: SeatWise

| Scenario | Detection | Automated Recovery | Manual / Operator Action |
| :--- | :--- | :--- | :--- |
| **PostgreSQL Unavailable** | Readiness `/ready` returns `503`; `db_client` throws | Booking/Reservation fails cleanly (`503`/`409`) with zero partial state | Restore PG primary / failover replica; `OutboxRelay` resumes automatically. |
| **Redis Outage** | `RedisSeatCache` 150ms timeout; `RedisRateLimiter` 100ms timeout | Cache falls back to PG; rate limiter fails open; zero double booking | Restart Redis; cache repopulates lazily on next read. |
| **Kafka Broker Down** | `KafkaEventProducer` returns error | Events remain `PENDING` in `messaging.outbox_events`; `OutboxRelay` retries with exponential backoff | Restart Kafka; `OutboxRelay` drains backlog automatically. |
| **Payment Gateway Timeout** | `GatewayOutcome::Timeout` | Payment stays `PROCESSING` (no double-charge); `ReconcileUncertainPayment` queries gateway status | Run reconciliation job or inspect `payment.payment_audit_logs`. |
| **Late Webhook After 5m Hold Expiry** | `ConfirmReservationSeats` returns `ReservationExpired` | `BookingSagaOrchestrator` triggers automatic compensation refund (`REFUNDED`) | None required; customer notified via `RefundCompleted`. |
| **Notification Worker Crash** | Consumer stops before `commitSync` | Kafka redelivers uncommitted messages; `IInboxDeduplicator` prevents duplicate emails | Container restarts via `restart: unless-stopped`. |
| **Poison-Pill Event** | `ValidationError` or unsupported `schema_version` | `ReliableConsumerDispatcher` routes to `seatwise.dlq` and commits offset | Inspect `seatwise.dlq` and replay after schema fix. |
