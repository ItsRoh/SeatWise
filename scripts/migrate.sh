#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

if [[ -f "${ROOT_DIR}/.env" ]]; then
  set -a
  # shellcheck disable=SC1091
  source "${ROOT_DIR}/.env"
  set +a
fi

PG_CONTAINER="${PG_CONTAINER:-seatwise-postgres}"
PG_USER="${POSTGRES_USER:-seatwise_app}"
PG_DB="${POSTGRES_DB:-seatwise}"

for file in "${ROOT_DIR}"/database/migrations/*.sql; do
  echo "Applying migration: $(basename "${file}")"
  docker exec -i "${PG_CONTAINER}" psql -v ON_ERROR_STOP=1 -U "${PG_USER}" -d "${PG_DB}" < "${file}"
done

echo "All migrations applied successfully."
