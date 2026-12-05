// SPDX-License-Identifier: MPL-2.0
// Screenshots for the manual (docs/img): not an assertion test.
import { test } from '@playwright/test';
test('screenshot', async ({ page }, info) => {
  await page.goto('./');
  await page.locator('#audio').click();
  await page.waitForTimeout(800);
  await page.locator('#play').click();
  await page.waitForTimeout(1200);
  await page.screenshot({ path: `docs/img/emulator-${info.project.name}.png`, fullPage: true });
});
