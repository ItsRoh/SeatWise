FROM seatwise-drogon-base:1.9.7 AS builder
WORKDIR /workspace
COPY apps/backend /workspace/apps/backend
COPY services/inventory-service /workspace/services/inventory-service
RUN cmake -S /workspace/services/inventory-service -B /workspace/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DSEATWISE_DOMAIN_BUILD_TESTS=OFF -DSEATWISE_DOMAIN_BUILD_DEMO=OFF \
    && cmake --build /workspace/build --parallel 2

FROM ubuntu:24.04 AS runtime
RUN apt-get update && apt-get install -y --no-install-recommends libpq5 libhiredis1.1.0 libjsoncpp25 uuid-runtime libssl3 curl ca-certificates && rm -rf /var/lib/apt/lists/*
COPY --from=builder /workspace/build/seatwise_inventory_service /app/seatwise_inventory_service
RUN useradd --system --create-home seatwise
USER seatwise
EXPOSE 8083
HEALTHCHECK --interval=10s --timeout=3s --retries=3 CMD curl -fsS http://localhost:8083/health || exit 1
ENTRYPOINT ["/app/seatwise_inventory_service"]
