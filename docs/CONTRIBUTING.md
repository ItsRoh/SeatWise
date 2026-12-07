# Contributing to SeatWise

Thank you for contributing to **SeatWise**! Before submitting a pull request, please read [AGENTS.md](../AGENTS.md) in full.

## Checklist
1. **Domain Purity:** Keep `apps/backend/libs/domain/` free of Drogon, PostgreSQL, Redis, or Kafka dependencies.
2. **Compiler Warnings:** All C++20 code must compile cleanly with `-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`.
3. **Database Changes:** Add new versioned SQL files under `database/migrations/`—never edit applied migrations.
4. **Tests Required:** Add GoogleTest unit/concurrency tests (`tests/unit/`) or Vitest component tests (`apps/frontend/src/`) for every new feature or bug fix.
5. **No Secrets:** Never commit `.env` files, passwords, JWT secrets, or API keys.
