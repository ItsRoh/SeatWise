#include "seatwise/infra/kafka/KafkaClient.hpp"

#include <nlohmann/json.hpp>
#include <stdexcept>

namespace seatwise::infra::kafka {

KafkaEventProducer::KafkaEventProducer(const std::string& bootstrap_servers,
                                       const std::string& client_id) {
    std::string errstr;
    std::unique_ptr<RdKafka::Conf> conf(RdKafka::Conf::create(RdKafka::Conf::CONF_GLOBAL));
    conf->set("bootstrap.servers", bootstrap_servers, errstr);
    conf->set("client.id", client_id, errstr);
    conf->set("acks", "all", errstr);
    conf->set("enable.idempotence", "true", errstr);

    producer_.reset(RdKafka::Producer::create(conf.get(), errstr));
    if (!producer_) {
        throw std::runtime_error("Failed to create Kafka producer: " + errstr);
    }
}

domain::Result<void> KafkaEventProducer::Publish(const std::string& topic,
                                                   const std::string& key,
                                                   const messaging::EventEnvelope& envelope) {
    const nlohmann::json payload = {
        {"event_id", envelope.event_id},
        {"event_type", messaging::ToString(envelope.event_type)},
        {"schema_version", envelope.schema_version},
        {"aggregate_type", envelope.aggregate_type},
        {"aggregate_id", envelope.aggregate_id},
        {"user_id", envelope.user_id},
        {"user_email", envelope.user_email},
        {"event_id_ref", envelope.event_id_ref},
        {"show_id", envelope.show_id},
        {"booking_id", envelope.booking_id},
        {"booking_reference", envelope.booking_reference},
        {"payment_id", envelope.payment_id},
        {"seat_labels", envelope.seat_labels},
        {"amount_minor", envelope.amount_minor},
        {"currency", envelope.currency},
        {"reason", envelope.reason},
    };
    const std::string body = payload.dump();

    const RdKafka::ErrorCode err = producer_->produce(
        topic,
        RdKafka::Topic::PARTITION_UA,
        RdKafka::Producer::RK_MSG_COPY,
        const_cast<char*>(body.data()),
        body.size(),
        key.data(),
        key.size(),
        0,
        nullptr);

    if (err != RdKafka::ERR_NO_ERROR) {
        return domain::Result<void>::Err(
            {domain::ErrorCode::Conflict, RdKafka::err2str(err)});
    }
    producer_->flush(1000);
    return domain::Result<void>::Ok();
}

KafkaConsumerRunner::KafkaConsumerRunner(const std::string& bootstrap_servers,
                                         const std::string& group_id,
                                         const std::vector<std::string>& topics,
                                         messaging::ReliableConsumerDispatcher& dispatcher,
                                         messaging::IEventHandler& handler)
    : dispatcher_(dispatcher), handler_(handler) {
    std::string errstr;
    std::unique_ptr<RdKafka::Conf> conf(RdKafka::Conf::create(RdKafka::Conf::CONF_GLOBAL));
    conf->set("bootstrap.servers", bootstrap_servers, errstr);
    conf->set("group.id", group_id, errstr);
    conf->set("enable.auto.commit", "false", errstr);
    conf->set("auto.offset.reset", "earliest", errstr);

    consumer_.reset(RdKafka::KafkaConsumer::create(conf.get(), errstr));
    if (!consumer_) {
        throw std::runtime_error("Failed to create Kafka consumer: " + errstr);
    }
    consumer_->subscribe(topics);
}

void KafkaConsumerRunner::PollOnce(int timeout_ms) {
    std::unique_ptr<RdKafka::Message> msg(consumer_->consume(timeout_ms));
    if (!msg || msg->err() != RdKafka::ERR_NO_ERROR) {
        return;
    }

    try {
        const auto j = nlohmann::json::parse(
            static_cast<const char*>(msg->payload()),
            static_cast<const char*>(msg->payload()) + msg->len());

        messaging::EventEnvelope env;
        env.event_id = j.value("event_id", "");
        env.schema_version = j.value("schema_version", "1.0");
        env.aggregate_type = j.value("aggregate_type", "");
        env.aggregate_id = j.value("aggregate_id", "");
        env.user_id = j.value("user_id", "");
        env.user_email = j.value("user_email", "");
        env.event_id_ref = j.value("event_id_ref", "");
        env.show_id = j.value("show_id", "");
        env.booking_id = j.value("booking_id", "");
        env.booking_reference = j.value("booking_reference", "");
        env.payment_id = j.value("payment_id", "");
        env.amount_minor = j.value("amount_minor", 0LL);
        env.currency = j.value("currency", "INR");
        env.reason = j.value("reason", "");

        const std::string et = j.value("event_type", "");
        if (et == "BookingConfirmed") env.event_type = messaging::EventType::BookingConfirmed;
        else if (et == "BookingCancelled") env.event_type = messaging::EventType::BookingCancelled;
        else if (et == "PaymentSucceeded") env.event_type = messaging::EventType::PaymentSucceeded;
        else if (et == "PaymentFailed") env.event_type = messaging::EventType::PaymentFailed;
        else if (et == "SeatsHeld") env.event_type = messaging::EventType::SeatsHeld;
        else if (et == "ReservationExpired") env.event_type = messaging::EventType::ReservationExpired;
        else if (et == "RefundCompleted") env.event_type = messaging::EventType::RefundCompleted;

        const auto res = dispatcher_.Dispatch(handler_, env);
        if (res.offset_committed) {
            consumer_->commitSync(msg.get());
        }
    } catch (...) {
        // Malformed JSON -> commit after DLQ/skip to prevent infinite poison-pill loop
        consumer_->commitSync(msg.get());
    }
}

}  // namespace seatwise::infra::kafka
