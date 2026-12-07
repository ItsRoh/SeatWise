# Threat Model: SeatWise (STRIDE Analysis)

**Version:** 1.0  
**Scope:** API Gateway, Auth, Catalog, Inventory, Booking, Payment, and Notification services.

---

## 1. Key Assets
1. **Seat Ownership Integrity** (`inventory.show_seats`)
2. **User Credentials & JWT Signing Keys** (`auth.users`, `JWT_SECRET`)
3. **Payment & Refund Ledger** (`payment.payments`, `payment.refunds`)
4. **Customer PII & Booking History** (`auth.users`, `booking.bookings`)

---

## 2. STRIDE Threats & Mitigations

| Category | Threat | Impact | Implemented Mitigation |
| :--- | :--- | :--- | :--- |
| **Spoofing** | Forged or tampered JWT access tokens | Unauthorized bookings or Organizer/Admin privilege escalation | HS256 JWT verification with constant-time signature check (`ConstantTimeEquals`), strict `iss` & `exp` validation, and `JWT_SECRET` loaded exclusively from env vars. |
| **Spoofing** | Spoofed payment gateway webhooks | Fraudulent booking confirmation without payment | HMAC-SHA256 webhook signature verification (`WEBHOOK_HMAC_SECRET`) + `provider_event_id` uniqueness in `payment.webhook_events`. |
| **Tampering** | SQL Injection on search/filter or booking endpoints | Data exfiltration or corruption | 100% parameterized Drogon SQL queries (`$1, $2, ...`); `InputValidator::IsValidUuid` rejects malformed IDs before query execution. |
| **Tampering** | Concurrent double-booking / race condition | Two users own the same seat | PostgreSQL `UPDATE ... WHERE status = 'AVAILABLE'` inside ACID transactions, canonical ascending `seat_id` lock ordering, and `UNIQUE (show_id, seat_id)`. |
| **Repudiation** | Disputed charges or silent state changes | Lack of forensic audit trail | Immutable `payment.payment_audit_logs`, `messaging.outbox_events`, and structured JSON logs carrying `correlation_id` and W3C `trace_id`. |
| **Information Disclosure** | Passwords, JWTs, or card data leaked in logs | Credential compromise | `SensitiveDataMasker` redacts `password`, `token`, `authorization`, `secret`, `card_number`, `cvv` (`***REDACTED***`); passwords hashed with PBKDF2-HMAC-SHA256 (100k iterations, random salt). |
| **Denial of Service** | Thundering herd / seat-hoarding / oversized payloads | Service exhaustion | Nginx rate limiting (`api_rate` 30r/s, `booking_rate` 10r/s), `client_max_body_size 1m`, `SET LOCAL lock_timeout = '2000ms'`, max 10 seats per booking, and `CircuitBreaker` on inter-service calls. |
| **Elevation of Privilege** | Customer calling Organizer/Admin routes | Unauthorized event/user manipulation | `RbacPolicy::CanManageEvents` and `RbacPolicy::IsAdmin` enforced on every privileged controller endpoint after `JwtAuthFilter`. |
