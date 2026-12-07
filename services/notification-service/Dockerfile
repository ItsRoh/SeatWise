FROM ubuntu:24.04 AS builder

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build pkg-config librdkafka-dev nlohmann-json3-dev ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /workspace
COPY apps/backend/libs/domain /workspace/apps/backend/libs/domain
COPY apps/backend/libs/messaging /workspace/apps/backend/libs/messaging
COPY apps/backend/libs/infra_kafka /workspace/apps/backend/libs/infra_kafka
COPY services/notification-service /workspace/services/notification-service

RUN cmake -S /workspace/services/notification-service -B /workspace/build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DSEATWISE_DOMAIN_BUILD_TESTS=OFF -DSEATWISE_DOMAIN_BUILD_DEMO=OFF \
    && cmake --build /workspace/build --parallel

FROM ubuntu:24.04 AS runtime
RUN apt-get update && apt-get install -y --no-install-recommends librdkafka++1 ca-certificates \
    && rm -rf /var/lib/apt/lists/*

COPY --from=builder /workspace/build/seatwise_notification_service /app/seatwise_notification_service
RUN useradd --system --create-home seatwise
USER seatwise
ENTRYPOINT ["/app/seatwise_notification_service"]
