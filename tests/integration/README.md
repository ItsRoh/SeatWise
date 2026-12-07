# Integration, E2E, and Load Tests

- `tests/integration/`: Multi-threaded PostgreSQL seat-locking concurrency tests, outbox tests, and API tests.
- `tests/e2e/`: End-to-end user flow tests (Register -> Browse -> Reserve -> Pay -> Ticket -> Cancel).
- `tests/load/`: k6 / Vegeta load-testing scripts for hot-show reservation spikes.
