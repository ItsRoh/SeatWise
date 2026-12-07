# =============================================================================
# SeatWise Frontend Dockerfile (React / TypeScript / Vite -> Nginx Static)
# =============================================================================
FROM node:20-alpine AS builder

WORKDIR /app
COPY apps/frontend/package*.json ./
RUN npm ci
COPY apps/frontend/ ./
RUN npm run build

FROM nginx:1.27-alpine AS runtime
COPY infrastructure/docker/frontend-nginx.conf /etc/nginx/conf.d/default.conf
COPY --from=builder /app/dist /usr/share/nginx/html
EXPOSE 80
HEALTHCHECK --interval=15s --timeout=3s --retries=3 \
    CMD wget -qO- http://localhost:80/ >/dev/null || exit 1
