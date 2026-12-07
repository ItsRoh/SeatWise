#include "seatwise/messaging/Workers.hpp"

#include <sstream>

namespace seatwise::messaging {
namespace {

std::string JoinSeats(const std::vector<std::string>& seats) {
    std::ostringstream oss;
    for (std::size_t i = 0; i < seats.size(); ++i) {
        if (i > 0) oss << ", ";
        oss << seats[i];
    }
    return oss.str();
}

}  // namespace

domain::Result<void> NotificationWorker::Handle(const EventEnvelope& envelope) {
    if (envelope.booking_id.empty() && envelope.event_type == EventType::BookingConfirmed) {
        return domain::Result<void>::Err(
            {domain::ErrorCode::ValidationError, "BookingConfirmed missing booking_id"});
    }

    const std::string recipient =
        envelope.user_email.empty() ? (envelope.user_id + "@seatwise.local") : envelope.user_email;

    if (envelope.event_type == EventType::BookingConfirmed) {
        const std::string seats_str = JoinSeats(envelope.seat_labels);
        const std::string ref = envelope.booking_reference.empty() ? envelope.booking_id
                                                                   : envelope.booking_reference;
        std::ostringstream body;
        body << "Booking Confirmed!\n"
             << "Reference: " << ref << "\n"
             << "Show: " << envelope.show_id << "\n"
             << "Seats: " << (seats_str.empty() ? "N/A" : seats_str) << "\n"
             << "Total Paid: " << envelope.amount_minor << " " << envelope.currency << "\n"
             << "Ticket Code: TKT-" << ref;

        auto sent = email_provider_.SendEmail(
            {recipient, "SeatWise Ticket Confirmation [" + ref + "]", body.str()});
        if (sent.IsErr()) return sent;

        history_feed_.push_back({envelope.user_id,
                                 envelope.booking_id,
                                 "BookingConfirmed",
                                 "Confirmed seats [" + seats_str + "] (Ref: " + ref + ")"});
        return domain::Result<void>::Ok();
    }

    if (envelope.event_type == EventType::BookingCancelled ||
        envelope.event_type == EventType::PaymentFailed ||
        envelope.event_type == EventType::RefundCompleted ||
        envelope.event_type == EventType::ReservationExpired) {
        const std::string name = ToString(envelope.event_type);
        auto sent = email_provider_.SendEmail(
            {recipient, "SeatWise Update: " + name, "Booking " + envelope.booking_id + ": " + envelope.reason});
        if (sent.IsErr()) return sent;

        history_feed_.push_back({envelope.user_id, envelope.booking_id, name, envelope.reason});
    }

    return domain::Result<void>::Ok();
}

domain::Result<void> AnalyticsConsumer::Handle(const EventEnvelope& envelope) {
    switch (envelope.event_type) {
        case EventType::BookingCreated:
            ++snapshot_.total_bookings;
            if (!envelope.event_id_ref.empty()) {
                ++snapshot_.event_popularity[envelope.event_id_ref];
            }
            break;
        case EventType::SeatsHeld:
            if (!envelope.show_id.empty()) {
                snapshot_.show_occupied_seats[envelope.show_id] +=
                    static_cast<std::int64_t>(envelope.seat_labels.size());
            }
            break;
        case EventType::BookingConfirmed:
            ++snapshot_.confirmed_bookings;
            break;
        case EventType::BookingCancelled:
            ++snapshot_.cancelled_bookings;
            if (!envelope.show_id.empty()) {
                snapshot_.show_occupied_seats[envelope.show_id] = std::max<std::int64_t>(
                    0,
                    snapshot_.show_occupied_seats[envelope.show_id] -
                        static_cast<std::int64_t>(envelope.seat_labels.size()));
            }
            break;
        case EventType::ReservationExpired:
            if (!envelope.show_id.empty()) {
                snapshot_.show_occupied_seats[envelope.show_id] = std::max<std::int64_t>(
                    0,
                    snapshot_.show_occupied_seats[envelope.show_id] -
                        static_cast<std::int64_t>(envelope.seat_labels.size()));
            }
            break;
        case EventType::PaymentSucceeded:
            ++snapshot_.successful_payments;
            snapshot_.total_revenue_minor += envelope.amount_minor;
            break;
        case EventType::PaymentFailed:
            ++snapshot_.failed_payments;
            break;
        case EventType::PaymentInitiated:
        case EventType::RefundCompleted:
            break;
    }
    return domain::Result<void>::Ok();
}

}  // namespace seatwise::messaging
