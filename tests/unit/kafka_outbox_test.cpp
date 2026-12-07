#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <vector>

#include "seatwise/messaging/Workers.hpp"

namespace {

using namespace seatwise::domain;
using namespace seatwise::messaging;

class FakeClock final : public IClock {
  public:
    explicit FakeClock(UtcTimePoint initial) : now_(initial) {}
    [[nodiscard]] UtcTimePoint NowUtc() const override { return now_; }
    void Advance(std::chrono::seconds delta) { now_ += delta; }

  private:
    UtcTimePoint now_;
};

class SimulatedBrokerProducer final : public IEventBrokerProducer {
  public:
    bool broker_online{true};
    std::vector<std::pair<std::string, EventEnvelope>> published;

    Result<void> Publish(const std::string& topic,
                         const std::string& /*key*/,
                         const EventEnvelope& envelope) override {
        if (!broker_online) {
            return Result<void>::Err({ErrorCode::Conflict, "Kafka broker unreachable"});
        }
        published.emplace_back(topic, envelope);
        return Result<void>::Ok();
    }
};

class FlakyHandler final : public IEventHandler {
  public:
    int fail_first_n{0};
    int calls{0};
    bool permanent_validation_fail{false};

    [[nodiscard]] std::string ConsumerGroup() const override { return "flaky-group"; }

    Result<void> Handle(const EventEnvelope& /*envelope*/) override {
        ++calls;
        if (permanent_validation_fail) {
            return Result<void>::Err({ErrorCode::ValidationError, "Poison pill payload"});
        }
        if (calls <= fail_first_n) {
            return Result<void>::Err({ErrorCode::Conflict, "Transient downstream error"});
        }
        return Result<void>::Ok();
    }
};

TEST(OutboxReliabilityTest, SurvivesKafkaOutageAndRecoversWhenBrokerRestarts) {
    FakeClock clock(UtcTimePoint(std::chrono::seconds(1'700'000'000)));
    InMemoryOutboxStore store;
    SimulatedBrokerProducer broker;
    OutboxRelay relay(store, broker, clock, 5);

    // 1. Kafka unavailable when booking commits to PostgreSQL outbox
    broker.broker_online = false;
    EventEnvelope env;
    env.event_id = "evt-1";
    env.event_type = EventType::BookingConfirmed;
    env.aggregate_id = "bk-1";
    env.booking_id = "bk-1";
    store.Enqueue({"ob-1", env, OutboxStatus::Pending, 0, clock.NowUtc(), clock.NowUtc()});

    const auto s1 = relay.RelayPendingBatch();
    EXPECT_EQ(s1.published, 0u);
    EXPECT_EQ(s1.retried, 1u);
    EXPECT_EQ(store.Find("ob-1")->status, OutboxStatus::Pending);

    // 2. Kafka restarts -> advance past backoff -> relay delivers event
    broker.broker_online = true;
    clock.Advance(std::chrono::seconds(10));
    const auto s2 = relay.RelayPendingBatch();
    EXPECT_EQ(s2.published, 1u);
    EXPECT_EQ(store.Find("ob-1")->status, OutboxStatus::Published);
    ASSERT_EQ(broker.published.size(), 1u);
    EXPECT_EQ(broker.published[0].first, "seatwise.booking.events");
}

TEST(OutboxReliabilityTest, MovesPermanentlyFailingOutboxEventsToDlq) {
    FakeClock clock(UtcTimePoint(std::chrono::seconds(1'700'000'000)));
    InMemoryOutboxStore store;
    SimulatedBrokerProducer broker;
    broker.broker_online = false;
    OutboxRelay relay(store, broker, clock, 2);

    EventEnvelope env;
    env.event_id = "evt-dead";
    env.event_type = EventType::PaymentSucceeded;
    env.aggregate_id = "pay-1";
    store.Enqueue({"ob-dead", env, OutboxStatus::Pending, 0, clock.NowUtc(), clock.NowUtc()});

    (void)relay.RelayPendingBatch();
    clock.Advance(std::chrono::seconds(10));
    const auto s2 = relay.RelayPendingBatch();
    EXPECT_EQ(s2.dlq, 1u);
    EXPECT_EQ(store.Find("ob-dead")->status, OutboxStatus::FailedDlq);
}

TEST(NotificationAndAnalyticsTest, DeduplicatesEventsAndTracksMetrics) {
    InMemoryInboxDeduplicator inbox;
    SimulatedBrokerProducer dlq;
    ReliableConsumerDispatcher dispatcher(inbox, dlq, 3);

    MockEmailProvider email_provider;
    NotificationWorker notifier(email_provider);
    AnalyticsConsumer analytics;

    EventEnvelope created;
    created.event_id = "e-created";
    created.event_type = EventType::BookingCreated;
    created.aggregate_id = "bk-1";
    created.event_id_ref = "ev-100";

    EventEnvelope held;
    held.event_id = "e-held";
    held.event_type = EventType::SeatsHeld;
    held.aggregate_id = "res-1";
    held.show_id = "sh-1";
    held.seat_labels = {"VIP-A-1", "VIP-A-2"};

    EventEnvelope paid;
    paid.event_id = "e-paid";
    paid.event_type = EventType::PaymentSucceeded;
    paid.aggregate_id = "pay-1";
    paid.amount_minor = 120000;

    EventEnvelope confirmed;
    confirmed.event_id = "e-conf";
    confirmed.event_type = EventType::BookingConfirmed;
    confirmed.aggregate_id = "bk-1";
    confirmed.booking_id = "bk-1";
    confirmed.booking_reference = "SW-999";
    confirmed.user_id = "u-1";
    confirmed.user_email = "alice@example.com";
    confirmed.show_id = "sh-1";
    confirmed.seat_labels = {"VIP-A-1", "VIP-A-2"};
    confirmed.amount_minor = 120000;

    // Dispatch BookingConfirmed twice (duplicate / consumer crash-restart replay)
    const auto d1 = dispatcher.Dispatch(notifier, confirmed);
    const auto d2 = dispatcher.Dispatch(notifier, confirmed);
    EXPECT_TRUE(d1.offset_committed);
    EXPECT_FALSE(d1.deduplicated);
    EXPECT_TRUE(d2.offset_committed);
    EXPECT_TRUE(d2.deduplicated);
    ASSERT_EQ(email_provider.SentEmails().size(), 1u);
    EXPECT_NE(email_provider.SentEmails()[0].body.find("SW-999"), std::string::npos);
    EXPECT_NE(email_provider.SentEmails()[0].body.find("VIP-A-1, VIP-A-2"), std::string::npos);

    // Analytics tracks popularity, occupancy, revenue, and deduplicates duplicates
    (void)dispatcher.Dispatch(analytics, created);
    (void)dispatcher.Dispatch(analytics, held);
    (void)dispatcher.Dispatch(analytics, paid);
    (void)dispatcher.Dispatch(analytics, paid);  // duplicate!
    (void)dispatcher.Dispatch(analytics, confirmed);

    EXPECT_EQ(analytics.Snapshot().total_bookings, 1);
    EXPECT_EQ(analytics.Snapshot().confirmed_bookings, 1);
    EXPECT_EQ(analytics.Snapshot().successful_payments, 1);
    EXPECT_EQ(analytics.Snapshot().total_revenue_minor, 120000);
    EXPECT_EQ(analytics.Snapshot().event_popularity.at("ev-100"), 1);
    EXPECT_EQ(analytics.Snapshot().show_occupied_seats.at("sh-1"), 2);
}

TEST(ConsumerReliabilityTest, RetriesTransientFailuresAndRoutesPoisonPillsToDlq) {
    InMemoryInboxDeduplicator inbox;
    SimulatedBrokerProducer dlq;
    ReliableConsumerDispatcher dispatcher(inbox, dlq, 3);

    // 1. Transient failure succeeds on 3rd attempt
    FlakyHandler flaky;
    flaky.fail_first_n = 2;
    EventEnvelope ev;
    ev.event_id = "e-retry";
    ev.aggregate_id = "bk-2";
    const auto r1 = dispatcher.Dispatch(flaky, ev);
    EXPECT_TRUE(r1.offset_committed);
    EXPECT_FALSE(r1.sent_to_dlq);
    EXPECT_EQ(r1.attempts, 3);

    // 2. Unsupported schema version -> routed immediately to seatwise.dlq
    EventEnvelope bad_ver;
    bad_ver.event_id = "e-ver";
    bad_ver.schema_version = "99.0";
    bad_ver.aggregate_id = "bk-3";
    const auto r2 = dispatcher.Dispatch(flaky, bad_ver);
    EXPECT_TRUE(r2.offset_committed);
    EXPECT_TRUE(r2.sent_to_dlq);
    ASSERT_EQ(dlq.published.size(), 1u);
    EXPECT_EQ(dlq.published[0].first, "seatwise.dlq");

    // 3. Non-retryable ValidationError -> routed to seatwise.dlq
    FlakyHandler poison;
    poison.permanent_validation_fail = true;
    EventEnvelope bad_payload;
    bad_payload.event_id = "e-poison";
    bad_payload.aggregate_id = "bk-4";
    const auto r3 = dispatcher.Dispatch(poison, bad_payload);
    EXPECT_TRUE(r3.offset_committed);
    EXPECT_TRUE(r3.sent_to_dlq);
    EXPECT_EQ(dlq.published.size(), 2u);
}

}  // namespace
