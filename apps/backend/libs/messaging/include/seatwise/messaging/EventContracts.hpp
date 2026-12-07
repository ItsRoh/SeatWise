#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "seatwise/domain/Types.hpp"

namespace seatwise::messaging {

enum class EventType {
    BookingCreated,
    SeatsHeld,
    PaymentInitiated,
    PaymentSucceeded,
    PaymentFailed,
    BookingConfirmed,
    BookingCancelled,
    ReservationExpired,
    RefundCompleted
};

[[nodiscard]] inline std::string ToString(EventType type) {
    switch (type) {
        case EventType::BookingCreated: return "BookingCreated";
        case EventType::SeatsHeld: return "SeatsHeld";
        case EventType::PaymentInitiated: return "PaymentInitiated";
        case EventType::PaymentSucceeded: return "PaymentSucceeded";
        case EventType::PaymentFailed: return "PaymentFailed";
        case EventType::BookingConfirmed: return "BookingConfirmed";
        case EventType::BookingCancelled: return "BookingCancelled";
        case EventType::ReservationExpired: return "ReservationExpired";
        case EventType::RefundCompleted: return "RefundCompleted";
    }
    return "Unknown";
}

[[nodiscard]] inline std::string TopicForEvent(EventType type) {
    switch (type) {
        case EventType::SeatsHeld:
        case EventType::ReservationExpired:
            return "seatwise.inventory.events";
        case EventType::PaymentInitiated:
        case EventType::PaymentSucceeded:
        case EventType::PaymentFailed:
        case EventType::RefundCompleted:
            return "seatwise.payment.events";
        case EventType::BookingCreated:
        case EventType::BookingConfirmed:
        case EventType::BookingCancelled:
            return "seatwise.booking.events";
    }
    return "seatwise.dlq";
}

struct EventEnvelope {
    std::string event_id;
    EventType event_type{EventType::BookingCreated};
    std::string schema_version{"1.0"};
    std::string aggregate_type;
    std::string aggregate_id;
    domain::UtcTimePoint occurred_at{};
    std::string trace_parent;

    // Structured event fields (version 1.0)
    std::string user_id;
    std::string user_email;
    std::string event_id_ref;
    std::string show_id;
    std::string booking_id;
    std::string booking_reference;
    std::string payment_id;
    std::vector<std::string> seat_labels;
    std::int64_t amount_minor{0};
    std::string currency{"INR"};
    std::string reason;
};

}  // namespace seatwise::messaging
