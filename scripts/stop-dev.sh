#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
COMPOSE_FILE="${ROOT_DIR}/infrastructure/docker/docker-compose.microservices.yml"

docker compose -f "${COMPOSE_FILE}" down
echo "SeatWise containers stopped (volumes preserved). Add -v to remove volumes."
