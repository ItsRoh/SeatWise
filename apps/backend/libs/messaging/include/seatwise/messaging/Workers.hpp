#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "seatwise/messaging/OutboxAndConsumer.hpp"

namespace seatwise::messaging {

struct EmailMessage {
    std::string to_email;
    std::string subject;
    std::string body;
};

struct BookingHistoryNotification {
    std::string user_id;
    std::string booking_id;
    std::string event_type;
    std::string summary;
};

class IMockEmailProvider {
  public:
    virtual ~IMockEmailProvider() = default;
    virtual domain::Result<void> SendEmail(const EmailMessage& msg) = 0;
};

class MockEmailProvider final : public IMockEmailProvider {
  public:
    domain::Result<void> SendEmail(const EmailMessage& msg) override {
        sent_emails_.push_back(msg);
        return domain::Result<void>::Ok();
    }
    [[nodiscard]] const std::vector<EmailMessage>& SentEmails() const noexcept {
        return sent_emails_;
    }

  private:
    std::vector<EmailMessage> sent_emails_;
};

// Notification Worker consuming BookingConfirmed and lifecycle events.
class NotificationWorker final : public IEventHandler {
  public:
    explicit NotificationWorker(IMockEmailProvider& email_provider)
        : email_provider_(email_provider) {}

    [[nodiscard]] std::string ConsumerGroup() const override { return "seatwise-notification-svc"; }
    domain::Result<void> Handle(const EventEnvelope& envelope) override;

    [[nodiscard]] const std::vector<BookingHistoryNotification>& HistoryFeed() const noexcept {
        return history_feed_;
    }

  private:
    IMockEmailProvider& email_provider_;
    std::vector<BookingHistoryNotification> history_feed_;
};

// Analytics Consumer tracking bookings, payments, popularity, revenue, and occupancy.
struct AnalyticsSnapshot {
    std::int64_t total_bookings{0};
    std::int64_t confirmed_bookings{0};
    std::int64_t cancelled_bookings{0};
    std::int64_t successful_payments{0};
    std::int64_t failed_payments{0};
    std::int64_t total_revenue_minor{0};
    std::map<std::string, std::int64_t> event_popularity;
    std::map<std::string, std::int64_t> show_occupied_seats;
};

class AnalyticsConsumer final : public IEventHandler {
  public:
    [[nodiscard]] std::string ConsumerGroup() const override { return "seatwise-analytics-svc"; }
    domain::Result<void> Handle(const EventEnvelope& envelope) override;

    [[nodiscard]] const AnalyticsSnapshot& Snapshot() const noexcept { return snapshot_; }

  private:
    AnalyticsSnapshot snapshot_;
};

}  // namespace seatwise::messaging
