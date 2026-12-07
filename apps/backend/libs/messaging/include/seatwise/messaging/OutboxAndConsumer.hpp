#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "seatwise/domain/Types.hpp"
#include "seatwise/messaging/EventContracts.hpp"

namespace seatwise::messaging {

enum class OutboxStatus { Pending, Published, FailedDlq };

struct OutboxRecord {
    std::string id;
    EventEnvelope envelope;
    OutboxStatus status{OutboxStatus::Pending};
    int retry_count{0};
    domain::UtcTimePoint next_retry_at{};
    domain::UtcTimePoint created_at{};
};

class IOutboxStore {
  public:
    virtual ~IOutboxStore() = default;
    virtual void Enqueue(OutboxRecord record) = 0;
    [[nodiscard]] virtual std::vector<OutboxRecord> FetchPendingBatch(
        domain::UtcTimePoint now, std::size_t limit) = 0;
    virtual void MarkPublished(const std::string& outbox_id) = 0;
    virtual void MarkRetry(const std::string& outbox_id,
                           int next_retry_count,
                           domain::UtcTimePoint next_retry_at,
                           bool move_to_dlq) = 0;
};

class IEventBrokerProducer {
  public:
    virtual ~IEventBrokerProducer() = default;
    virtual domain::Result<void> Publish(const std::string& topic,
                                         const std::string& key,
                                         const EventEnvelope& envelope) = 0;
};

// Transactional Outbox Relay: polls pending outbox records and publishes to Kafka
// with bounded exponential backoff, moving permanently failing records to DLQ.
class OutboxRelay {
  public:
    OutboxRelay(IOutboxStore& store,
                IEventBrokerProducer& producer,
                const domain::IClock& clock,
                int max_retries = 5)
        : store_(store), producer_(producer), clock_(clock), max_retries_(max_retries) {}

    struct RelayStats {
        std::size_t published{0};
        std::size_t retried{0};
        std::size_t dlq{0};
    };

    RelayStats RelayPendingBatch(std::size_t batch_size = 100);

  private:
    IOutboxStore& store_;
    IEventBrokerProducer& producer_;
    const domain::IClock& clock_;
    int max_retries_;
};

// Consumer-side deduplication (backed by messaging.inbox_events in PostgreSQL)
class IInboxDeduplicator {
  public:
    virtual ~IInboxDeduplicator() = default;
    [[nodiscard]] virtual bool IsProcessed(const std::string& event_id,
                                           const std::string& consumer_group) const = 0;
    virtual void MarkProcessed(const std::string& event_id,
                               const std::string& consumer_group) = 0;
};

class IEventHandler {
  public:
    virtual ~IEventHandler() = default;
    [[nodiscard]] virtual std::string ConsumerGroup() const = 0;
    virtual domain::Result<void> Handle(const EventEnvelope& envelope) = 0;
};

// Reliable Consumer Pipeline:
// - Validates schema_version ("1.0")
// - Deduplicates via IInboxDeduplicator
// - Retries transient failures up to max_retries
// - Routes poison/unrecoverable messages to seatwise.dlq
// - Commits offset ONLY after durable processing or DLQ handoff
class ReliableConsumerDispatcher {
  public:
    ReliableConsumerDispatcher(IInboxDeduplicator& inbox,
                               IEventBrokerProducer& dlq_producer,
                               int max_retries = 3)
        : inbox_(inbox), dlq_producer_(dlq_producer), max_retries_(max_retries) {}

    struct DispatchResult {
        bool offset_committed{false};
        bool deduplicated{false};
        bool sent_to_dlq{false};
        int attempts{0};
    };

    DispatchResult Dispatch(IEventHandler& handler, const EventEnvelope& envelope);

  private:
    IInboxDeduplicator& inbox_;
    IEventBrokerProducer& dlq_producer_;
    int max_retries_;
};

// In-Memory stores for unit/reliability testing without external brokers
class InMemoryOutboxStore final : public IOutboxStore {
  public:
    void Enqueue(OutboxRecord record) override {
        records_.insert_or_assign(record.id, std::move(record));
    }

    std::vector<OutboxRecord> FetchPendingBatch(domain::UtcTimePoint now,
                                                std::size_t limit) override {
        std::vector<OutboxRecord> out;
        for (const auto& [_, rec] : records_) {
            if (rec.status == OutboxStatus::Pending && rec.next_retry_at <= now) {
                out.push_back(rec);
                if (out.size() >= limit) break;
            }
        }
        return out;
    }

    void MarkPublished(const std::string& outbox_id) override {
        if (auto it = records_.find(outbox_id); it != records_.end()) {
            it->second.status = OutboxStatus::Published;
        }
    }

    void MarkRetry(const std::string& outbox_id,
                   int next_retry_count,
                   domain::UtcTimePoint next_retry_at,
                   bool move_to_dlq) override {
        if (auto it = records_.find(outbox_id); it != records_.end()) {
            it->second.retry_count = next_retry_count;
            it->second.next_retry_at = next_retry_at;
            it->second.status = move_to_dlq ? OutboxStatus::FailedDlq : OutboxStatus::Pending;
        }
    }

    [[nodiscard]] std::optional<OutboxRecord> Find(const std::string& id) const {
        auto it = records_.find(id);
        return it == records_.end() ? std::nullopt : std::optional<OutboxRecord>(it->second);
    }

  private:
    std::map<std::string, OutboxRecord> records_;
};

class InMemoryInboxDeduplicator final : public IInboxDeduplicator {
  public:
    [[nodiscard]] bool IsProcessed(const std::string& event_id,
                                   const std::string& consumer_group) const override {
        return processed_.contains({event_id, consumer_group});
    }
    void MarkProcessed(const std::string& event_id,
                       const std::string& consumer_group) override {
        processed_.insert({event_id, consumer_group});
    }

  private:
    std::set<std::pair<std::string, std::string>> processed_;
};

}  // namespace seatwise::messaging
