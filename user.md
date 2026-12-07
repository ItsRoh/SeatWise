# SeatWise — Detailed User Setup & Run Guide

This guide explains step by step how to build, run, seed, verify, and shut down **SeatWise** on **Windows 11 (PowerShell)** and **macOS / Linux / WSL2**.

---

## 1. Prerequisites

1. **Docker Desktop** (with **WSL2 backend** enabled on Windows):
   ```powershell
   docker --version
   docker compose version
   ```
2. **Node.js >= 20** (only needed if you want to run the frontend dev server or Vitest outside Docker).
3. **Git** to clone the repository.

---

## 2. Configure Local Environment Variables (`.env`)

Copy `.env.example` to `.env` in the repository root (`SeatWise/`):

**PowerShell:**
```powershell
Copy-Item .env.example .env
```

**macOS / Linux / WSL:**
```bash
cp .env.example .env
```

Open `.env` and replace the placeholder secrets with local development values (never commit `.env` to Git):

```env
POSTGRES_PASSWORD=SeatWisePg9f4c2a8e7b1d6a3c
REDIS_PASSWORD=SeatWiseRedis5e2a9d4f8c1b7e30
JWT_SECRET=sw_jwt_8f3b9d1e4a7c2f609b5e1d8a3c7f4e2b9a1d6c8e0f3a5b7c
WEBHOOK_HMAC_SECRET=sw_whk_4c8e1a6b9d2f7035a8c4e1b6d9f2a5c7e0b3d8f1a4c6e9b2
GRAFANA_ADMIN_USER=admin
GRAFANA_ADMIN_PASSWORD=SeatWiseGrafana7c3e9a1b
```

> **Requirement:** `JWT_SECRET` must be at least **16 characters** long; otherwise `auth-service`, `catalog-service`, `booking-service`, and `payment-service` will refuse to start.

---

## 3. Build the Shared Drogon Base Image (One-Time Step)

Compiling Drogon `v1.9.7` once into a shared base image prevents Docker Desktop from running out of memory during parallel builds and makes future service rebuilds fast:

```powershell
docker build -f infrastructure/docker/drogon-base.Dockerfile -t seatwise-drogon-base:1.9.7 .
```

*(Expect this one-time build to take a few minutes; Docker caches it afterward.)*

---

## 4. Start the Application Stack

### Option A: Distributed Microservices Stack (Recommended)
Starts PostgreSQL 16, Redis 7, Apache Kafka (KRaft), all 6 C++20 microservices (`auth-service`, `catalog-service`, `inventory-service`, `booking-service`, `payment-service`, `notification-service`), the React frontend, and the Nginx API Gateway (`http://localhost:80`):

```powershell
docker compose -f infrastructure/docker/docker-compose.microservices.yml --env-file .env up --build -d
```

### Option B: Modular Monolith + Prometheus & Grafana Stack
Starts PostgreSQL, Redis, Kafka, the single `backend` monolith, `notification-service`, `frontend`, `nginx`, **Prometheus (`:9090`)**, and **Grafana (`:3001`)**:

```powershell
docker compose -f infrastructure/docker/docker-compose.yml --env-file .env up --build -d
```

### Verify All Containers Are Healthy
Wait ~15–20 seconds after startup, then check:
```powershell
docker compose -f infrastructure/docker/docker-compose.microservices.yml --env-file .env ps
```
All services should show `Up` / `(healthy)`.

---

## 5. Apply Database Migrations & Seed Data

On a fresh database volume, Docker mounts `database/migrations/` automatically, and running them manually is safe (`IF NOT EXISTS` / `ON CONFLICT DO NOTHING`).

**PowerShell** *(note: PowerShell uses `Get-Content ... |`, not `<`)*:
```powershell
Get-Content database/migrations/001_init_schemas.sql | docker exec -i seatwise-ms-postgres psql -U seatwise_app -d seatwise
Get-Content database/migrations/002_payment_idempotency_and_audit.sql | docker exec -i seatwise-ms-postgres psql -U seatwise_app -d seatwise
Get-Content database/seeds/001_dev_seed.sql | docker exec -i seatwise-ms-postgres psql -U seatwise_app -d seatwise
```

**macOS / Linux / WSL:**
```bash
docker exec -i seatwise-ms-postgres psql -U seatwise_app -d seatwise < database/migrations/001_init_schemas.sql
docker exec -i seatwise-ms-postgres psql -U seatwise_app -d seatwise < database/migrations/002_payment_idempotency_and_audit.sql
docker exec -i seatwise-ms-postgres psql -U seatwise_app -d seatwise < database/seeds/001_dev_seed.sql
```

*(If running Option B `docker-compose.yml`, replace `seatwise-ms-postgres` with `seatwise-postgres`.)*

---

## 6. Access & Test the Running Application

1. **API Gateway Health Check:**
   ```powershell
   Invoke-WebRequest -Uri http://localhost/health -UseBasicParsing | Select-Object -ExpandProperty Content
   ```
   Expected output: `{"status":"UP","service":"seatwise-api-gateway"}`
2. **Events API Check:**
   ```powershell
   Invoke-WebRequest -Uri http://localhost/api/v1/events -UseBasicParsing | Select-Object -ExpandProperty Content
   ```
3. **Open the Web UI:** Visit **`http://localhost/`** in your browser.
   - Click **Create Account** (`/register`) to register a customer.
   - Go to **Events** (`/events`) → select **Interstellar IMAX Experience** → **Choose Seats**.
   - Select seats on the interactive seat map → click **Hold Seats for 5 Minutes** → complete checkout with **Mock UPI** or **Mock Card** (or test **Simulate Payment Failure**).
   - View **My Bookings** (`/bookings`) to inspect or cancel & refund a booking.
4. **Monitoring (if using `docker-compose.yml`):**
   - Prometheus: `http://localhost:9090`
   - Grafana: `http://localhost:3001` (login with `GRAFANA_ADMIN_USER` / `GRAFANA_ADMIN_PASSWORD` from `.env`)

---

## 7. Running Automated Tests

### C++20 Unit, Concurrency, Saga & Observability Tests (in WSL / Linux)
```bash
cmake -S apps/backend/libs/auth -B ~/seatwise_auth_build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSEATWISE_AUTH_BUILD_TESTS=ON -DSEATWISE_DOMAIN_BUILD_DEMO=OFF
cmake --build ~/seatwise_auth_build --parallel && ctest --test-dir ~/seatwise_auth_build --output-on-failure

cmake -S apps/backend/libs/messaging -B ~/seatwise_msg_build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSEATWISE_MESSAGING_BUILD_TESTS=ON -DSEATWISE_DOMAIN_BUILD_TESTS=OFF -DSEATWISE_DOMAIN_BUILD_DEMO=OFF
cmake --build ~/seatwise_msg_build --parallel && ctest --test-dir ~/seatwise_msg_build --output-on-failure

cmake -S apps/backend/libs/observability -B ~/seatwise_obs_build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSEATWISE_OBS_BUILD_TESTS=ON -DSEATWISE_DOMAIN_BUILD_TESTS=OFF -DSEATWISE_DOMAIN_BUILD_DEMO=OFF
cmake --build ~/seatwise_obs_build --parallel && ctest --test-dir ~/seatwise_obs_build --output-on-failure
```

### Frontend Checks (TypeScript, ESLint, Vitest, Vite Build)
```powershell
cd apps/frontend
npm install
npm run typecheck
npm run lint
npm test
npm run build
```

---

## 8. Stopping, Restarting & Resetting

- **Stop containers (keep database data):**
  ```powershell
  docker compose -f infrastructure/docker/docker-compose.microservices.yml --env-file .env down
  ```
- **Start it again later without rebuilding:**
  ```powershell
  docker compose -f infrastructure/docker/docker-compose.microservices.yml --env-file .env up -d
  ```
- **Stop containers and wipe database/Redis/Kafka volumes (clean reset):**
  ```powershell
  docker compose -f infrastructure/docker/docker-compose.microservices.yml --env-file .env down -v
  ```

---

## 9. Common Troubleshooting

- **Always pass `--env-file .env`:** Running `docker compose -f infrastructure/docker/docker-compose.microservices.yml ps` without `--env-file .env` will fail with missing `JWT_SECRET` / `POSTGRES_PASSWORD`.
- **`localhost` refuses connection:** Run `docker compose ... ps` and `docker compose ... logs --tail=30 nginx` to verify `nginx` and all upstream services are `Up`.
- **Changed `POSTGRES_PASSWORD` after first boot:** PostgreSQL stores its initial password in the Docker volume. Run `down -v` and `up -d` to reinitialize with the new password.
