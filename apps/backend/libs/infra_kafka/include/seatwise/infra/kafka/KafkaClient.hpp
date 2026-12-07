#pragma once

#include <librdkafka/rdkafkacpp.h>

#include <memory>
#include <string>

#include "seatwise/messaging/OutboxAndConsumer.hpp"

namespace seatwise::infra::kafka {

// Production librdkafka++ producer with idempotence & acks=all.
class KafkaEventProducer final : public messaging::IEventBrokerProducer {
  public:
    KafkaEventProducer(const std::string& bootstrap_servers, const std::string& client_id);

    domain::Result<void> Publish(const std::string& topic,
                                 const std::string& key,
                                 const messaging::EventEnvelope& envelope) override;

  private:
    std::unique_ptr<RdKafka::Producer> producer_;
};

// Production librdkafka++ consumer with manual offset commit (enable.auto.commit=false).
class KafkaConsumerRunner {
  public:
    KafkaConsumerRunner(const std::string& bootstrap_servers,
                        const std::string& group_id,
                        const std::vector<std::string>& topics,
                        messaging::ReliableConsumerDispatcher& dispatcher,
                        messaging::IEventHandler& handler);

    void PollOnce(int timeout_ms = 500);

  private:
    std::unique_ptr<RdKafka::KafkaConsumer> consumer_;
    messaging::ReliableConsumerDispatcher& dispatcher_;
    messaging::IEventHandler& handler_;
};

}  // namespace seatwise::infra::kafka
