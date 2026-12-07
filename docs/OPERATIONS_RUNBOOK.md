# Operations Runbook: SeatWise

## 1. Startup & Health Verification
```bash
./scripts/start-dev.sh
curl -fsS http://localhost/health
curl -fsS http://localhost/api/v1/ready
```

## 2. Database Migrations & Seeding
```bash
./scripts/migrate.sh
docker exec -i seatwise-ms-postgres psql -U seatwise_app -d seatwise < database/seeds/001_dev_seed.sql
```

## 3. Incident Playbooks
- **Outbox Backlog Growing:** Check Kafka health (`docker compose logs kafka`), then verify `SELECT status, COUNT(*) FROM messaging.outbox_events GROUP BY status;`.
- **Stuck `PROCESSING` Payments:** Query `SELECT id, booking_id, created_at FROM payment.payments WHERE status = 'PROCESSING' AND created_at < NOW() - INTERVAL '2 minutes';` and invoke reconciliation.
- **Dead-Letter Queue Inspection:** Consume `seatwise.dlq` via `kafka-console-consumer.sh` or query `messaging.outbox_events WHERE status = 'FAILED_DLQ'`.

## 4. Clean Shutdown
```bash
./scripts/stop-dev.sh
```
