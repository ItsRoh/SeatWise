#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
COMPOSE_FILE="${ROOT_DIR}/infrastructure/docker/docker-compose.microservices.yml"

if [[ ! -f "${ROOT_DIR}/.env" ]]; then
  cp "${ROOT_DIR}/.env.example" "${ROOT_DIR}/.env"
  echo "Created .env from .env.example (dev defaults)."
fi

docker compose -f "${COMPOSE_FILE}" --env-file "${ROOT_DIR}/.env" up --build -d

echo "Waiting for API Gateway health..."
for _ in $(seq 1 30); do
  if curl -fsS http://localhost/health >/dev/null 2>&1; then
    echo "SeatWise is UP at http://localhost/"
    exit 0
  fi
  sleep 2
done

echo "Gateway health check timed out." >&2
exit 1
