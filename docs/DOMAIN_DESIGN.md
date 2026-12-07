# Domain Layer Design & UML: SeatWise (Pure C++20)

**Location:** `apps/backend/libs/domain/`  
**Dependency Rule:** Zero dependencies on Drogon, PostgreSQL, Redis, or Kafka.

---

## 1. UML Class Diagram

```mermaid
classDiagram
    class User {
        -UserId id_
        -Email email_
        -UserRole role_
        +PromoteTo(UserRole)
        +Deactivate()
    }

    class Venue {
        -VenueId id_
        -std::string city_
    }

    class Auditorium {
        -AuditoriumId id_
        -std::vector~Seat~ seats_
    }

    class Seat {
        -SeatId id_
        -SeatTier tier_
        -double price_multiplier_
    }

    class Event {
        -EventId id_
        -EventCategory category_
        -EventStatus status_
    }

    class Show {
        -ShowId id_
        -Money base_price_
        -ShowStatus status_
        +Publish() Result~void~
    }

    class ShowSeat {
        -ShowSeatId id_
        -ShowSeatStatus status_
        -std::optional~ReservationId~ reservation_id_
        +Hold(ReservationId, now, expires_at) Result~void~
        +ConfirmBooking(ReservationId, now) Result~void~
        +Release() void
    }

    class Reservation {
        -ReservationId id_
        -std::vector~SeatId~ seat_ids_
        -ReservationStatus status_
        +IsExpiredAt(now) bool
    }

    class Booking {
        -BookingId id_
        -std::shared_ptr~IBookingState~ state_
        -std::vector~BookingItem~ items_
        -Money total_amount_
        +MarkHeld(ReservationId, expires_at) Result~void~
        +MarkPaymentPending() Result~void~
        +Confirm(now) Result~void~
        +Cancel(now) Result~void~
    }

    class IBookingState {
        <<interface>>
        +Hold() Result~IBookingState~
        +StartPayment() Result~IBookingState~
        +Confirm() Result~IBookingState~
        +FailPayment() Result~IBookingState~
        +Expire() Result~IBookingState~
        +Cancel() Result~IBookingState~
        +StartRefund() Result~IBookingState~
        +CompleteRefund() Result~IBookingState~
    }

    class Payment {
        -PaymentId id_
        -PaymentStatus status_
        -Money amount_
    }

    class Refund {
        -RefundId id_
        -RefundStatus status_
        -Money amount_
    }

    class WaitlistEntry {
        -WaitlistEntryId id_
        -int desired_seats_
        -WaitlistStatus status_
    }

    class IPricingStrategy {
        <<interface>>
        +CalculateSeatPrice(Show, ShowSeat, PricingContext) Money
    }

    class IPaymentGateway {
        <<interface>>
        +Charge(PaymentId, Money) GatewayChargeResult
        +Refund(providerTxId, Money) GatewayRefundResult
    }

    class IDomainEventObserver {
        <<interface>>
        +OnEvent(DomainEvent) void
    }

    class BookingWorkflowFacade {
        +SelectAndHoldSeats(...) Result~Booking~
        +CheckoutAndPay(...) Result~Booking~
        +CancelAndRefund(...) Result~Booking~
        +SweepExpiredReservations() size_t
    }

    Venue "1" *-- "*" Auditorium
    Auditorium "1" *-- "*" Seat
    Event "1" -- "*" Show
    Show "1" -- "*" ShowSeat
    Booking "1" *-- "*" BookingItem
    Booking --> IBookingState : State Pattern
    Payment "1" -- "*" Refund
    BookingWorkflowFacade --> SeatInventoryService
    BookingWorkflowFacade --> PricingService
    BookingWorkflowFacade --> BookingService
    BookingWorkflowFacade --> PaymentService
    BookingWorkflowFacade --> WaitlistService
    PricingService --> IPricingStrategy : Strategy Pattern
    PaymentService --> IPaymentGateway : Adapter + Factory
    NotificationService ..|> IDomainEventObserver : Observer Pattern
```

---

## 2. Design Patterns & Problems Solved

| Pattern | Domain Component | Actual Design Problem Solved |
| :--- | :--- | :--- |
| **State** | `IBookingState`, `CreatedState`, `HeldState`, `PaymentPendingState`, `ConfirmedState`, `ExpiredState`, `PaymentFailedState`, `CancelledState`, `RefundPendingState`, `RefundedState` | Eliminates fragile `switch`/`if-else` transition checks scattered across methods; guarantees illegal lifecycle jumps (e.g., `CREATED -> CONFIRMED` or `CONFIRMED -> EXPIRED`) are rejected deterministically. |
| **Strategy** | `IPricingStrategy`, `StandardTierPricingStrategy`, `PeakOccupancyPricingStrategy`, `EarlyBirdPricingStrategy` | Allows `PricingService` to swap dynamic pricing algorithms at runtime (tier multipliers, occupancy surge, early-bird discounts) without modifying `Booking` or `ShowSeat`. |
| **Observer** | `IDomainEventObserver`, `DomainEventBus`, `NotificationService` | Decouples `BookingService`, `SeatInventoryService`, `PaymentService`, and `WaitlistService` from notification delivery and audit logging. |
| **Repository** | `IUserRepository`, `IEventRepository`, `ISeatInventoryRepository`, `IBookingRepository`, `IPaymentRepository`, `IReservationRepository`, `IWaitlistRepository` | Isolates domain business rules from PostgreSQL/Drogon persistence; enables fast, deterministic in-memory unit testing. |
| **Adapter** | `IPaymentGateway`, `MockPaymentGatewayAdapter`, `SimulatedThirdPartySdk` | Translates external payment provider SDK/HTTP contracts into clean domain `GatewayChargeResult` / `GatewayRefundResult` value types. |
| **Factory** | `PaymentGatewayFactory` | Centralizes gateway adapter construction (`AlwaysSucceed`, `AlwaysFail`, or future `StripeAdapter`/`RazorpayAdapter`) based on configuration. |
| **Facade** | `BookingWorkflowFacade` | Provides a clean, cohesive entry point for multi-service workflows (`SelectAndHoldSeats`, `CheckoutAndPay`, `CancelAndRefund`, `SweepExpiredReservations`) without forcing controllers to coordinate 6 services directly. |
