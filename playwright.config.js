// SPDX-License-Identifier: MPL-2.0
import { defineConfig } from '@playwright/test';
export default defineConfig({
  testDir: 'tests/web',
  timeout: 60000,
  use: { baseURL: 'http://localhost:8765/technobox/', launchOptions: { args: ['--autoplay-policy=no-user-gesture-required'] } },
  webServer: { command: 'node tools/serve.mjs build/web-dist 8765 /technobox/', url: 'http://localhost:8765/technobox/', reuseExistingServer: true },
  projects: [
    { name: 'desktop', use: { browserName: 'chromium', viewport: { width: 1400, height: 1000 } } },
    { name: 'touch', use: { browserName: 'chromium', viewport: { width: 390, height: 844 }, hasTouch: true, isMobile: true } },
  ],
});
