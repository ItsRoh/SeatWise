# =============================================================================
# SeatWise Backend Dockerfile (C++20 / Drogon / PostgreSQL / Redis / Kafka)
# =============================================================================
FROM ubuntu:24.04 AS builder

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    cmake \
    ninja-build \
    git \
    pkg-config \
    libpq-dev \
    libhiredis-dev \
    librdkafka-dev \
    nlohmann-json3-dev \
    libgtest-dev \
    libjsoncpp-dev \
    uuid-dev \
    zlib1g-dev \
    libssl-dev \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

# Build and install Drogon
RUN git clone --depth 1 --branch v1.9.7 https://github.com/drogonframework/drogon.git /tmp/drogon \
    && cd /tmp/drogon \
    && git submodule update --init --recursive \
    && cmake -B build -G Ninja \
       -DCMAKE_BUILD_TYPE=Release \
       -DBUILD_EXAMPLES=OFF \
       -DBUILD_CTL=OFF \
       -DBUILD_ORM=ON \
    && cmake --build build --parallel \
    && cmake --install build \
    && rm -rf /tmp/drogon

WORKDIR /workspace
COPY apps/backend /workspace/apps/backend
COPY tests/unit /workspace/tests/unit

RUN cmake -S /workspace/apps/backend -B /workspace/build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DSEATWISE_BUILD_TESTS=ON \
    && cmake --build /workspace/build --parallel \
    && ctest --test-dir /workspace/build --output-on-failure

FROM ubuntu:24.04 AS runtime

RUN apt-get update && apt-get install -y --no-install-recommends \
    libpq5 \
    libhiredis1.1.0 \
    librdkafka++1 \
    libjsoncpp25 \
    uuid-runtime \
    libssl3 \
    curl \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY --from=builder /workspace/build/seatwise_monolith /app/seatwise_monolith

RUN useradd --system --create-home seatwise
USER seatwise

EXPOSE 8080
HEALTHCHECK --interval=10s --timeout=3s --start-period=10s --retries=3 \
    CMD curl -fsS http://localhost:8080/api/v1/health || exit 1

ENTRYPOINT ["/app/seatwise_monolith"]
