#include "seatwise/domain/Services.hpp"

#include <algorithm>
#include <ranges>
#include <set>

namespace seatwise::domain {

// -----------------------------------------------------------------------------
// UserService
// -----------------------------------------------------------------------------
Result<User> UserService::RegisterUser(UserId id,
                                       Email email,
                                       std::string full_name,
                                       UserRole role) {
    if (repo_.FindByEmail(email).has_value()) {
        return Result<User>::Err({ErrorCode::Conflict, "Email already registered"});
    }
    User user(std::move(id), std::move(email), std::move(full_name), role, clock_.NowUtc());
    auto saved = repo_.Save(user);
    if (saved.IsErr()) return Result<User>::Err(saved.Error());
    return Result<User>::Ok(std::move(user));
}

Result<User> UserService::GetUser(const UserId& id) const {
    auto found = repo_.FindById(id);
    if (!found.has_value()) {
        return Result<User>::Err({ErrorCode::NotFound, "User not found"});
    }
    return Result<User>::Ok(std::move(*found));
}

// -----------------------------------------------------------------------------
// EventService
// -----------------------------------------------------------------------------
Result<Venue> EventService::CreateVenue(Venue venue) {
    auto saved = event_repo_.SaveVenue(venue);
    if (saved.IsErr()) return Result<Venue>::Err(saved.Error());
    return Result<Venue>::Ok(std::move(venue));
}

Result<Auditorium> EventService::CreateAuditorium(Auditorium auditorium) {
    auto saved = event_repo_.SaveAuditorium(auditorium);
    if (saved.IsErr()) return Result<Auditorium>::Err(saved.Error());
    return Result<Auditorium>::Ok(std::move(auditorium));
}

Result<Event> EventService::CreateEvent(Event event) {
    auto saved = event_repo_.SaveEvent(event);
    if (saved.IsErr()) return Result<Event>::Err(saved.Error());
    return Result<Event>::Ok(std::move(event));
}

Result<Show> EventService::ScheduleShow(Show show) {
    auto saved = event_repo_.SaveShow(show);
    if (saved.IsErr()) return Result<Show>::Err(saved.Error());
    return Result<Show>::Ok(std::move(show));
}

Result<Show> EventService::PublishShow(const ShowId& show_id) {
    auto show = event_repo_.FindShowById(show_id);
    if (!show.has_value()) {
        return Result<Show>::Err({ErrorCode::NotFound, "Show not found"});
    }
    auto audi = event_repo_.FindAuditoriumById(show->GetAuditoriumId());
    if (!audi.has_value()) {
        return Result<Show>::Err({ErrorCode::NotFound, "Auditorium not found"});
    }

    auto pub_res = show->Publish();
    if (pub_res.IsErr()) return Result<Show>::Err(pub_res.Error());

    std::vector<ShowSeat> show_seats;
    show_seats.reserve(audi->Seats().size());
    for (const auto& seat : audi->Seats()) {
        show_seats.emplace_back(
            ShowSeatId(show->Id().Value() + "_" + seat.Id().Value()),
            show->Id(),
            seat.Id(),
            seat.Tier(),
            seat.Label(),
            seat.PriceMultiplier(),
            show->BasePrice());
    }

    auto inv_res = inventory_repo_.SaveShowSeats(show_seats);
    if (inv_res.IsErr()) return Result<Show>::Err(inv_res.Error());

    auto save_res = event_repo_.SaveShow(*show);
    if (save_res.IsErr()) return Result<Show>::Err(save_res.Error());

    return Result<Show>::Ok(std::move(*show));
}

std::vector<Event> EventService::ListActiveEvents() const {
    return event_repo_.ListActiveEvents();
}

// -----------------------------------------------------------------------------
// PricingService
// -----------------------------------------------------------------------------
Money PricingService::PriceSeat(const Show& show,
                                const ShowSeat& seat,
                                const PricingContext& ctx) const {
    return strategy_->CalculateSeatPrice(show, seat, ctx);
}

Money PricingService::CalculateTotal(const Show& show,
                                     const std::vector<ShowSeat>& seats,
                                     const PricingContext& ctx) const {
    Money total(0, show.BasePrice().GetCurrency());
    for (const auto& seat : seats) {
        total = total.Add(PriceSeat(show, seat, ctx));
    }
    return total;
}

// -----------------------------------------------------------------------------
// SeatInventoryService
// -----------------------------------------------------------------------------
std::vector<ShowSeat> SeatInventoryService::GetSeatMap(const ShowId& show_id) const {
    return seat_repo_.FindByShow(show_id);
}

double SeatInventoryService::ComputeOccupancyRatio(const ShowId& show_id) const {
    const auto seats = seat_repo_.FindByShow(show_id);
    if (seats.empty()) return 0.0;
    const auto now = clock_.NowUtc();
    std::size_t occupied = 0;
    for (const auto& seat : seats) {
        if (!seat.IsAvailableAt(now)) {
            ++occupied;
        }
    }
    return static_cast<double>(occupied) / static_cast<double>(seats.size());
}

Result<Reservation> SeatInventoryService::HoldSeats(const ReservationId& reservation_id,
                                                    const ShowId& show_id,
                                                    const UserId& user_id,
                                                    std::vector<SeatId> seat_ids,
                                                    std::chrono::seconds ttl) {
    if (seat_ids.empty() || seat_ids.size() > 10) {
        return Result<Reservation>::Err(
            {ErrorCode::ValidationError, "Must select between 1 and 10 seats"});
    }

    // Deduplicate and sort canonically to prevent lock-order deadlocks.
    std::set<SeatId> unique_ids(seat_ids.begin(), seat_ids.end());
    std::vector<SeatId> sorted_ids(unique_ids.begin(), unique_ids.end());

    auto seats = seat_repo_.FindByShowAndSeatIds(show_id, sorted_ids);
    if (seats.size() != sorted_ids.size()) {
        return Result<Reservation>::Err(
            {ErrorCode::NotFound, "One or more requested seats do not exist for this show"});
    }

    const auto now = clock_.NowUtc();
    const auto expires_at = now + ttl;

    for (auto& seat : seats) {
        auto hold_res = seat.Hold(reservation_id, now, expires_at);
        if (hold_res.IsErr()) {
            return Result<Reservation>::Err(hold_res.Error());
        }
    }

    Reservation reservation(reservation_id, show_id, user_id, sorted_ids, now, expires_at);

    auto save_seats = seat_repo_.SaveShowSeats(seats);
    if (save_seats.IsErr()) return Result<Reservation>::Err(save_seats.Error());

    auto save_res = res_repo_.Save(reservation);
    if (save_res.IsErr()) return Result<Reservation>::Err(save_res.Error());

    event_bus_.Publish(SeatsHeldEvent{
        reservation_id, show_id, user_id, sorted_ids.size(), expires_at});

    return Result<Reservation>::Ok(std::move(reservation));
}

Result<void> SeatInventoryService::ConfirmReservationSeats(const ReservationId& reservation_id) {
    auto res = res_repo_.FindById(reservation_id);
    if (!res.has_value()) {
        return Result<void>::Err({ErrorCode::NotFound, "Reservation not found"});
    }

    const auto now = clock_.NowUtc();
    auto mark_res = res->MarkConfirmed(now);
    if (mark_res.IsErr()) {
        return mark_res;
    }

    auto seats = seat_repo_.FindByShowAndSeatIds(res->GetShowId(), res->SeatIds());
    for (auto& seat : seats) {
        auto confirm_seat = seat.ConfirmBooking(reservation_id, now);
        if (confirm_seat.IsErr()) {
            return confirm_seat;
        }
    }

    auto save_seats = seat_repo_.SaveShowSeats(seats);
    if (save_seats.IsErr()) return save_seats;
    return res_repo_.Save(*res);
}

Result<void> SeatInventoryService::ReleaseReservationSeats(const ReservationId& reservation_id) {
    auto res = res_repo_.FindById(reservation_id);
    if (!res.has_value()) {
        return Result<void>::Err({ErrorCode::NotFound, "Reservation not found"});
    }

    auto seats = seat_repo_.FindByShowAndSeatIds(res->GetShowId(), res->SeatIds());
    for (auto& seat : seats) {
        if (seat.HeldByReservation() == reservation_id) {
            seat.Release();
        }
    }
    auto rel_res = res->Release();
    if (rel_res.IsErr()) return rel_res;

    auto save_seats = seat_repo_.SaveShowSeats(seats);
    if (save_seats.IsErr()) return save_seats;
    auto save_res = res_repo_.Save(*res);
    if (save_res.IsErr()) return save_res;

    event_bus_.Publish(
        SeatsReleasedEvent{res->GetShowId(), seats.size(), clock_.NowUtc()});
    return Result<void>::Ok();
}

std::size_t SeatInventoryService::ReleaseExpiredReservations() {
    const auto now = clock_.NowUtc();
    auto expired = res_repo_.FindExpiredActive(now);
    std::size_t released_total = 0;

    for (auto& res : expired) {
        auto seats = seat_repo_.FindByShowAndSeatIds(res.GetShowId(), res.SeatIds());
        std::size_t released_for_res = 0;
        for (auto& seat : seats) {
            if (seat.HeldByReservation() == res.Id() && seat.Status() == ShowSeatStatus::Held) {
                seat.Release();
                ++released_for_res;
            }
        }
        (void)res.MarkExpired();
        (void)seat_repo_.SaveShowSeats(seats);
        (void)res_repo_.Save(res);

        if (released_for_res > 0) {
            released_total += released_for_res;
            event_bus_.Publish(SeatsReleasedEvent{res.GetShowId(), released_for_res, now});
        }
    }
    return released_total;
}

// -----------------------------------------------------------------------------
// BookingService
// -----------------------------------------------------------------------------
Result<Booking> BookingService::CreateBooking(BookingId id,
                                              UserId user_id,
                                              ShowId show_id,
                                              std::vector<BookingItem> items,
                                              Money total_amount) {
    Booking booking(std::move(id),
                    std::move(user_id),
                    std::move(show_id),
                    std::move(items),
                    total_amount,
                    clock_.NowUtc());
    auto saved = repo_.Save(booking);
    if (saved.IsErr()) return Result<Booking>::Err(saved.Error());
    return Result<Booking>::Ok(std::move(booking));
}

Result<Booking> BookingService::AttachHold(const BookingId& booking_id,
                                           const ReservationId& reservation_id,
                                           UtcTimePoint expires_at) {
    auto booking = repo_.FindById(booking_id);
    if (!booking.has_value()) return Result<Booking>::Err({ErrorCode::NotFound, "Booking not found"});
    auto res = booking->MarkHeld(reservation_id, expires_at);
    if (res.IsErr()) return Result<Booking>::Err(res.Error());
    (void)repo_.Save(*booking);
    return Result<Booking>::Ok(std::move(*booking));
}

Result<Booking> BookingService::MarkPaymentPending(const BookingId& booking_id) {
    auto booking = repo_.FindById(booking_id);
    if (!booking.has_value()) return Result<Booking>::Err({ErrorCode::NotFound, "Booking not found"});
    auto res = booking->MarkPaymentPending();
    if (res.IsErr()) return Result<Booking>::Err(res.Error());
    (void)repo_.Save(*booking);
    return Result<Booking>::Ok(std::move(*booking));
}

Result<Booking> BookingService::ConfirmBooking(const BookingId& booking_id) {
    auto booking = repo_.FindById(booking_id);
    if (!booking.has_value()) return Result<Booking>::Err({ErrorCode::NotFound, "Booking not found"});
    const auto now = clock_.NowUtc();
    auto res = booking->Confirm(now);
    if (res.IsErr()) return Result<Booking>::Err(res.Error());
    (void)repo_.Save(*booking);

    event_bus_.Publish(BookingConfirmedEvent{
        booking->Id(), booking->GetUserId(), booking->GetShowId(), booking->TotalAmount(), now});
    return Result<Booking>::Ok(std::move(*booking));
}

Result<Booking> BookingService::MarkPaymentFailed(const BookingId& booking_id) {
    auto booking = repo_.FindById(booking_id);
    if (!booking.has_value()) return Result<Booking>::Err({ErrorCode::NotFound, "Booking not found"});
    auto res = booking->MarkPaymentFailed();
    if (res.IsErr()) return Result<Booking>::Err(res.Error());
    (void)repo_.Save(*booking);
    return Result<Booking>::Ok(std::move(*booking));
}

Result<Booking> BookingService::ExpireBooking(const BookingId& booking_id) {
    auto booking = repo_.FindById(booking_id);
    if (!booking.has_value()) return Result<Booking>::Err({ErrorCode::NotFound, "Booking not found"});
    auto res = booking->Expire();
    if (res.IsErr()) return Result<Booking>::Err(res.Error());
    (void)repo_.Save(*booking);
    return Result<Booking>::Ok(std::move(*booking));
}

Result<Booking> BookingService::CancelBooking(const BookingId& booking_id) {
    auto booking = repo_.FindById(booking_id);
    if (!booking.has_value()) return Result<Booking>::Err({ErrorCode::NotFound, "Booking not found"});
    const auto now = clock_.NowUtc();
    auto res = booking->Cancel(now);
    if (res.IsErr()) return Result<Booking>::Err(res.Error());
    (void)repo_.Save(*booking);

    event_bus_.Publish(BookingCancelledEvent{
        booking->Id(), booking->GetUserId(), booking->GetShowId(), now});
    return Result<Booking>::Ok(std::move(*booking));
}

Result<Booking> BookingService::MarkRefundPending(const BookingId& booking_id) {
    auto booking = repo_.FindById(booking_id);
    if (!booking.has_value()) return Result<Booking>::Err({ErrorCode::NotFound, "Booking not found"});
    auto res = booking->MarkRefundPending();
    if (res.IsErr()) return Result<Booking>::Err(res.Error());
    (void)repo_.Save(*booking);
    return Result<Booking>::Ok(std::move(*booking));
}

Result<Booking> BookingService::MarkRefunded(const BookingId& booking_id) {
    auto booking = repo_.FindById(booking_id);
    if (!booking.has_value()) return Result<Booking>::Err({ErrorCode::NotFound, "Booking not found"});
    auto res = booking->MarkRefunded();
    if (res.IsErr()) return Result<Booking>::Err(res.Error());
    (void)repo_.Save(*booking);
    return Result<Booking>::Ok(std::move(*booking));
}

Result<Booking> BookingService::GetBooking(const BookingId& booking_id) const {
    auto booking = repo_.FindById(booking_id);
    if (!booking.has_value()) return Result<Booking>::Err({ErrorCode::NotFound, "Booking not found"});
    return Result<Booking>::Ok(std::move(*booking));
}

// -----------------------------------------------------------------------------
// PaymentService
// -----------------------------------------------------------------------------
Result<Payment> PaymentService::ProcessPayment(PaymentId payment_id,
                                               const BookingId& booking_id,
                                               const UserId& user_id,
                                               Money amount) {
    Payment payment(payment_id, booking_id, user_id, amount, clock_.NowUtc());
    const auto charge = gateway_->Charge(payment_id, amount);

    if (charge.succeeded) {
        (void)payment.MarkSucceeded(charge.provider_tx_id);
        (void)repo_.SavePayment(payment);
        return Result<Payment>::Ok(std::move(payment));
    }

    (void)payment.MarkFailed(charge.failure_reason);
    (void)repo_.SavePayment(payment);
    event_bus_.Publish(PaymentFailedEvent{payment_id, booking_id, user_id, charge.failure_reason});
    return Result<Payment>::Err({ErrorCode::PaymentDeclined, charge.failure_reason});
}

Result<Refund> PaymentService::InitiateAndCompleteRefund(RefundId refund_id,
                                                         const PaymentId& payment_id,
                                                         std::string reason) {
    auto payment = repo_.FindPaymentById(payment_id);
    if (!payment.has_value()) {
        return Result<Refund>::Err({ErrorCode::NotFound, "Payment not found"});
    }

    auto pending_res = payment->MarkRefundPending();
    if (pending_res.IsErr()) {
        return Result<Refund>::Err(pending_res.Error());
    }
    (void)repo_.SavePayment(*payment);

    Refund refund(refund_id, payment_id, payment->Amount(), std::move(reason), clock_.NowUtc());
    const auto gw_refund = gateway_->Refund(payment->ProviderTxId().value_or(""), payment->Amount());
    if (!gw_refund.succeeded) {
        (void)refund.MarkFailed();
        (void)repo_.SaveRefund(refund);
        return Result<Refund>::Err({ErrorCode::PaymentDeclined, gw_refund.failure_reason});
    }

    (void)refund.MarkSucceeded(gw_refund.provider_refund_id);
    (void)payment->MarkRefunded();
    (void)repo_.SaveRefund(refund);
    (void)repo_.SavePayment(*payment);

    event_bus_.Publish(RefundCompletedEvent{
        refund_id, payment_id, payment->GetBookingId(), payment->GetUserId(), payment->Amount()});
    return Result<Refund>::Ok(std::move(refund));
}

// -----------------------------------------------------------------------------
// WaitlistService
// -----------------------------------------------------------------------------
Result<WaitlistEntry> WaitlistService::JoinWaitlist(WaitlistEntryId id,
                                                    const ShowId& show_id,
                                                    const UserId& user_id,
                                                    int desired_seats) {
    WaitlistEntry entry(std::move(id), show_id, user_id, desired_seats, clock_.NowUtc());
    auto saved = repo_.Save(entry);
    if (saved.IsErr()) return Result<WaitlistEntry>::Err(saved.Error());
    return Result<WaitlistEntry>::Ok(std::move(entry));
}

std::vector<WaitlistEntry> WaitlistService::NotifyEligibleWaiters(const ShowId& show_id,
                                                                  std::size_t available_seats) {
    auto waiting = repo_.FindWaitingByShowFifo(show_id);
    std::vector<WaitlistEntry> notified;
    std::size_t remaining = available_seats;
    const auto now = clock_.NowUtc();

    for (auto& entry : waiting) {
        if (static_cast<std::size_t>(entry.DesiredSeats()) <= remaining) {
            if (entry.MarkNotified(now).IsOk()) {
                (void)repo_.Save(entry);
                notified.push_back(entry);
                remaining -= static_cast<std::size_t>(entry.DesiredSeats());
                event_bus_.Publish(WaitlistNotifiedEvent{
                    entry.Id(), entry.GetShowId(), entry.GetUserId(), entry.DesiredSeats()});
            }
        }
        if (remaining == 0) break;
    }
    return notified;
}

// -----------------------------------------------------------------------------
// NotificationService (Observer Pattern)
// -----------------------------------------------------------------------------
void NotificationService::OnEvent(const DomainEvent& event) {
    std::visit(
        [this](const auto& ev) {
            using T = std::decay_t<decltype(ev)>;
            if constexpr (std::is_same_v<T, BookingConfirmedEvent>) {
                records_.push_back({ev.user_id,
                                    "BookingConfirmed",
                                    "Booking " + ev.booking_id.Value() + " confirmed!"});
            } else if constexpr (std::is_same_v<T, BookingCancelledEvent>) {
                records_.push_back({ev.user_id,
                                    "BookingCancelled",
                                    "Booking " + ev.booking_id.Value() + " cancelled."});
            } else if constexpr (std::is_same_v<T, PaymentFailedEvent>) {
                records_.push_back({ev.user_id,
                                    "PaymentFailed",
                                    "Payment failed for booking " + ev.booking_id.Value() + ": " +
                                        ev.reason});
            } else if constexpr (std::is_same_v<T, RefundCompletedEvent>) {
                records_.push_back({ev.user_id,
                                    "RefundCompleted",
                                    "Refund completed for booking " + ev.booking_id.Value()});
            } else if constexpr (std::is_same_v<T, WaitlistNotifiedEvent>) {
                records_.push_back({ev.user_id,
                                    "WaitlistNotified",
                                    "Seats available for show " + ev.show_id.Value()});
            }
        },
        event);
}

// -----------------------------------------------------------------------------
// BookingWorkflowFacade (Facade Pattern)
// -----------------------------------------------------------------------------
Result<Booking> BookingWorkflowFacade::SelectAndHoldSeats(BookingId booking_id,
                                                            ReservationId reservation_id,
                                                            const UserId& user_id,
                                                            const ShowId& show_id,
                                                            std::vector<SeatId> seat_ids) {
    auto show = event_repo_.FindShowById(show_id);
    if (!show.has_value()) {
        return Result<Booking>::Err({ErrorCode::NotFound, "Show not found"});
    }

    auto hold_res = inventory_svc_.HoldSeats(reservation_id, show_id, user_id, std::move(seat_ids));
    if (hold_res.IsErr()) {
        return Result<Booking>::Err(hold_res.Error());
    }

    const auto& reservation = hold_res.Value();
    const auto all_seats = inventory_svc_.GetSeatMap(show_id);
    std::vector<ShowSeat> selected_seats;
    for (const auto& s : all_seats) {
        if (s.HeldByReservation() == reservation.Id()) {
            selected_seats.push_back(s);
        }
    }

    const auto now = clock_.NowUtc();
    const auto hours_until = std::chrono::duration_cast<std::chrono::hours>(
        show->StartTime() > now ? show->StartTime() - now : std::chrono::seconds(0));
    const PricingContext ctx{inventory_svc_.ComputeOccupancyRatio(show_id), hours_until};

    std::vector<BookingItem> items;
    items.reserve(selected_seats.size());
    Money total(0, show->BasePrice().GetCurrency());
    for (const auto& s : selected_seats) {
        const Money priced = pricing_svc_.PriceSeat(*show, s, ctx);
        items.emplace_back(s.GetSeatId(), s.Label(), priced);
        total = total.Add(priced);
    }

    auto created = booking_svc_.CreateBooking(
        booking_id, user_id, show_id, std::move(items), total);
    if (created.IsErr()) return created;

    return booking_svc_.AttachHold(booking_id, reservation.Id(), reservation.ExpiresAt());
}

Result<Booking> BookingWorkflowFacade::CheckoutAndPay(const BookingId& booking_id,
                                                        PaymentId payment_id) {
    auto pending = booking_svc_.MarkPaymentPending(booking_id);
    if (pending.IsErr()) return pending;

    const auto& booking = pending.Value();
    auto pay_res = payment_svc_.ProcessPayment(
        std::move(payment_id), booking.Id(), booking.GetUserId(), booking.TotalAmount());
    if (pay_res.IsErr()) {
        (void)booking_svc_.MarkPaymentFailed(booking_id);
        return Result<Booking>::Err(pay_res.Error());
    }

    if (booking.GetReservationId().has_value()) {
        auto confirm_inv = inventory_svc_.ConfirmReservationSeats(*booking.GetReservationId());
        if (confirm_inv.IsErr()) {
            return Result<Booking>::Err(confirm_inv.Error());
        }
    }

    return booking_svc_.ConfirmBooking(booking_id);
}

Result<Booking> BookingWorkflowFacade::CancelAndRefund(const BookingId& booking_id,
                                                         RefundId refund_id,
                                                         const PaymentId& payment_id,
                                                         std::string reason) {
    auto booking_res = booking_svc_.GetBooking(booking_id);
    if (booking_res.IsErr()) return booking_res;
    const bool was_confirmed = booking_res.Value().Status() == BookingStatus::Confirmed;

    auto cancelled = booking_svc_.CancelBooking(booking_id);
    if (cancelled.IsErr()) return cancelled;

    if (cancelled.Value().GetReservationId().has_value()) {
        (void)inventory_svc_.ReleaseReservationSeats(*cancelled.Value().GetReservationId());
        (void)waitlist_svc_.NotifyEligibleWaiters(
            cancelled.Value().GetShowId(), cancelled.Value().Items().size());
    }

    if (was_confirmed) {
        auto refund_pending = booking_svc_.MarkRefundPending(booking_id);
        if (refund_pending.IsErr()) return refund_pending;

        auto refund_res = payment_svc_.InitiateAndCompleteRefund(
            std::move(refund_id), payment_id, std::move(reason));
        if (refund_res.IsErr()) return Result<Booking>::Err(refund_res.Error());

        return booking_svc_.MarkRefunded(booking_id);
    }

    return cancelled;
}

std::size_t BookingWorkflowFacade::SweepExpiredReservations() {
    return inventory_svc_.ReleaseExpiredReservations();
}

}  // namespace seatwise::domain
