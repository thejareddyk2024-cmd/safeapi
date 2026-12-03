import { defineConfig } from '@playwright/test';
export default defineConfig({
  testDir: './tests', fullyParallel: false, workers: 1, timeout: 45000,
  use: { baseURL: 'http://127.0.0.1:5199', headless: true, screenshot: 'only-on-failure' },
  reporter: 'list',
  webServer: [
    { command: 'node ../backend/tests/browser-server.js', url: 'http://127.0.0.1:31990/api/health', reuseExistingServer: false, timeout: 45000 },
    { command: 'npm run preview -- --port 5199', url: 'http://127.0.0.1:5199', env: { SAFEAPI_BACKEND_URL: 'http://127.0.0.1:31990' }, reuseExistingServer: false }
  ]
});

