# High-Level Design (HLD): SeatWise Microservices

**Version:** 2.0 (Distributed Microservices)

---

## 1. Distributed Microservices Architecture

```mermaid
flowchart TB
    Client["React + TypeScript + Vite SPA"] -->|"HTTPS / REST"| Nginx["Nginx API Gateway (Rate Limit, Size Limit, Timeouts)"]

    Nginx -->|"/api/v1/auth/*"| AuthSvc["auth-service (:8081)"]
    Nginx -->|"/api/v1/events*, /api/v1/shows"| CatalogSvc["catalog-service (:8082)"]
    Nginx -->|"/api/v1/shows/*/seats"| InvSvc["inventory-service (:8083 / gRPC :9083)"]
    Nginx -->|"/api/v1/bookings*, /api/v1/users/me/bookings"| BookSvc["booking-service (:8084)"]
    Nginx -->|"/api/v1/payments*, /api/v1/webhooks/*"| PaySvc["payment-service (:8085 / gRPC :9085)"]

    BookSvc -->|"gRPC ReserveSeats / ConfirmSeats / ReleaseSeats"| InvSvc
    BookSvc -->|"gRPC CreatePaymentIntent / QueryStatus / InitiateRefund"| PaySvc
    BookSvc -->|"gRPC GetShowDetails"| CatalogSvc

    PG[("PostgreSQL 16 (Schema-Isolated per Service)")]
    Redis[("Redis 7 (Seat Cache & Rate Limit)")]
    Kafka[["Apache Kafka KRaft (Event Bus + seatwise.dlq)"]]

    AuthSvc --> PG
    CatalogSvc --> PG
    InvSvc --> PG
    BookSvc --> PG
    PaySvc --> PG

    InvSvc <--> Redis
    BookSvc -->|"Outbox Relay"| Kafka
    InvSvc -->|"Outbox Relay"| Kafka
    PaySvc -->|"Outbox Relay"| Kafka

    Kafka -->|"Manual Offset + Inbox Dedup"| NotifSvc["notification-service (:8086)"]
    Kafka -->|"Manual Offset + Inbox Dedup"| Analytics["analytics-consumer"]
```

---

## 2. Distributed Booking Saga Sequence (Cross-Service)

```mermaid
sequenceDiagram
    autonumber
    actor User
    participant GW as Nginx Gateway
    participant Book as booking-service
    participant Inv as inventory-service
    participant Pay as payment-service
    participant Kafka as Kafka + Outbox
    participant Notif as notification-service

    User->>GW: POST /api/v1/bookings (Idempotency-Key)
    GW->>Book: Forward with JWT
    Book->>Inv: gRPC ReserveSeats(showId, sortedSeatIds, ttl=300s)
    Inv-->>Book: ReservationSuccess(expiresAt, items)
    Book-->>User: 201 Created (HELD)

    User->>GW: POST /api/v1/payments (bookingId, method)
    GW->>Pay: Forward
    Pay->>Pay: Close DB tx, call MockGateway (UPI/Card)
    alt Payment Succeeded
        Pay->>Kafka: Outbox -> PaymentSucceeded
        Kafka->>Book: Confirm booking + gRPC ConfirmSeats(Inv)
        Book->>Kafka: Outbox -> BookingConfirmed
        Kafka->>Notif: Send confirmation email & ticket
    else Payment Failed
        Pay->>Kafka: Outbox -> PaymentFailed
        Kafka->>Book: Compensate -> PAYMENT_FAILED + gRPC ReleaseSeats(Inv)
    end
```
