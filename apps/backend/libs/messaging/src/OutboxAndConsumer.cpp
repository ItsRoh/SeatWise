#include "seatwise/messaging/OutboxAndConsumer.hpp"

#include <algorithm>

namespace seatwise::messaging {

OutboxRelay::RelayStats OutboxRelay::RelayPendingBatch(std::size_t batch_size) {
    RelayStats stats{};
    const auto now = clock_.NowUtc();
    const auto batch = store_.FetchPendingBatch(now, batch_size);

    for (const auto& rec : batch) {
        const std::string topic = TopicForEvent(rec.envelope.event_type);
        const auto pub = producer_.Publish(topic, rec.envelope.aggregate_id, rec.envelope);
        if (pub.IsOk()) {
            store_.MarkPublished(rec.id);
            ++stats.published;
        } else {
            const int next_retry = rec.retry_count + 1;
            const bool to_dlq = next_retry >= max_retries_;
            const int backoff_sec = std::min(60, 1 << std::min(6, next_retry));
            store_.MarkRetry(
                rec.id, next_retry, now + std::chrono::seconds(backoff_sec), to_dlq);
            if (to_dlq) {
                (void)producer_.Publish("seatwise.dlq", rec.envelope.aggregate_id, rec.envelope);
                ++stats.dlq;
            } else {
                ++stats.retried;
            }
        }
    }
    return stats;
}

ReliableConsumerDispatcher::DispatchResult ReliableConsumerDispatcher::Dispatch(
    IEventHandler& handler, const EventEnvelope& envelope) {
    DispatchResult result{};
    const std::string group = handler.ConsumerGroup();

    // 1. Validate event schema version
    if (envelope.schema_version != "1.0") {
        (void)dlq_producer_.Publish("seatwise.dlq", envelope.aggregate_id, envelope);
        result.sent_to_dlq = true;
        result.offset_committed = true;
        return result;
    }

    // 2. Idempotent deduplication check
    if (inbox_.IsProcessed(envelope.event_id, group)) {
        result.deduplicated = true;
        result.offset_committed = true;
        return result;
    }

    // 3. Bounded retry loop; commit offset only after durable inbox mark or DLQ handoff
    for (int attempt = 1; attempt <= max_retries_; ++attempt) {
        result.attempts = attempt;
        const auto handled = handler.Handle(envelope);
        if (handled.IsOk()) {
            inbox_.MarkProcessed(envelope.event_id, group);
            result.offset_committed = true;
            return result;
        }
        if (handled.Error().code == domain::ErrorCode::ValidationError) {
            break;  // Non-retryable poison pill -> route to DLQ immediately
        }
    }

    (void)dlq_producer_.Publish("seatwise.dlq", envelope.aggregate_id, envelope);
    result.sent_to_dlq = true;
    result.offset_committed = true;
    return result;
}

}  // namespace seatwise::messaging
