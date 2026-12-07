#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build/backend"

cmake -S "${ROOT_DIR}/apps/backend" -B "${BUILD_DIR}" \
  -DCMAKE_BUILD_TYPE=Release \
  -DSEATWISE_BUILD_TESTS=ON

cmake --build "${BUILD_DIR}" --parallel
