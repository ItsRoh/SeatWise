#include <atomic>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>

#include "seatwise/infra/kafka/KafkaClient.hpp"
#include "seatwise/messaging/Workers.hpp"

namespace {
std::atomic<bool> g_running{true};

void HandleSignal(int /*sig*/) {
    g_running.store(false);
}
}  // namespace

int main() {
    std::signal(SIGINT, HandleSignal);
    std::signal(SIGTERM, HandleSignal);

    const char* brokers_env = std::getenv("KAFKA_BOOTSTRAP_SERVERS");
    const std::string brokers = (brokers_env && brokers_env[0] != '\0') ? brokers_env : "kafka:9092";

    seatwise::messaging::InMemoryInboxDeduplicator inbox;
    seatwise::infra::kafka::KafkaEventProducer dlq_producer(brokers, "seatwise-notification-dlq");
    seatwise::messaging::ReliableConsumerDispatcher dispatcher(inbox, dlq_producer, 3);

    seatwise::messaging::MockEmailProvider email_provider;
    seatwise::messaging::NotificationWorker worker(email_provider);

    seatwise::infra::kafka::KafkaConsumerRunner runner(
        brokers,
        "seatwise-notification-svc",
        {"seatwise.booking.events", "seatwise.payment.events", "seatwise.inventory.events"},
        dispatcher,
        worker);

    std::cout << "{\"level\":\"info\",\"service\":\"notification-service\",\"message\":\"Started\"}\n";
    while (g_running.load()) {
        runner.PollOnce(500);
    }
    return 0;
}
