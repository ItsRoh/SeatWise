import { defineConfig } from '@playwright/test';

export default defineConfig({
  testDir: '.',
  timeout: 30000,
  use: {
    baseURL: process.env.SEATWISE_UI_URL || 'http://localhost:80',
    headless: true,
  },
});
