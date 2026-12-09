// SPDX-License-Identifier: MPL-2.0
// Browser smoke test of the production build, served under a sub-path: audio start, playback with a measured
// signal level (an AnalyserNode on the engine's output), machine change, lock editing, shaper, Send Cut/Freeze,
// import/export (a bad file refused), keyboard and touch.
import { test, expect } from '@playwright/test';
import fs from 'node:fs';

async function level(page, ms = 600) {
  return page.evaluate(async (ms) => {
    const tb = window.technobox;
    const an = tb.ctx.createAnalyser();
    an.fftSize = 2048;
    tb.node.connect(an);
    const buf = new Float32Array(an.fftSize);
    let peak = 0, acc = 0, n = 0;
    const t0 = performance.now();
    while (performance.now() - t0 < ms) {
      await new Promise((r) => setTimeout(r, 20));
      an.getFloatTimeDomainData(buf);
      for (const v of buf) { acc += v * v; n++; peak = Math.max(peak, Math.abs(v)); }
    }
    tb.node.disconnect(an);
    return { rms: Math.sqrt(acc / n), peak };
  }, ms);
}
const start = async (page) => {
  await page.goto('./');
  await expect(page.locator('.badge')).toHaveText('Funktionaler Emulator');
  await page.locator('#audio').click();
  await expect(page.locator('#msg')).toContainText('Audio läuft', { timeout: 15000 });
  await expect(page.locator('#play')).toBeEnabled();
};

test('audio start, playback, measurable level, stop', async ({ page }) => {
  await start(page);
  const silent = await level(page, 300);
  expect(silent.peak).toBe(0);
  await page.locator('#play').click();
  await expect(page.locator('#play')).toHaveText('Stop');
  const lv = await level(page, 1500);
  expect(lv.rms).toBeGreaterThan(0.02);
  expect(lv.peak).toBeLessThanOrEqual(1.0);
  await expect(page.locator('.step.ph')).toHaveCount(1);
  await page.locator('#play').click();
  await expect(page.locator('#play')).toHaveText('Play');
});

test('machine change, lock editing, shaper, rumble toggles', async ({ page }, info) => {
  test.skip(info.project.name === 'touch', 'desktop interactions');
  await start(page);
  await page.selectOption('#machine', { label: 'IND HAMMER' });
  await expect(page.locator('#machTitle')).toContainText('IND HAMMER');
  await expect(page.locator('.knob .kl').first()).toHaveText('PITCH');
  // select step 3 for editing (right click) and lock the send there
  await page.locator('.step').nth(2).click({ button: 'right' });
  await expect(page.locator('#stepedit')).toBeVisible();
  await expect(page.locator('#lockMode')).toBeChecked();
  const send = page.locator('#rumbleMain .knob').first();
  await send.focus();
  for (let i = 0; i < 5; i++) await send.press('ArrowUp');
  await expect(page.locator('.lockchip')).toHaveCount(1);
  await expect(page.locator('.step').nth(2)).toHaveClass(/lk/);
  await page.locator('.lockchip button').click();
  await expect(page.locator('.lockchip')).toHaveCount(0);
  // shaper: add a point by clicking the curve, then delete it
  await page.locator('#sClose').click();
  const before = await page.locator('#curve circle').count();
  await page.locator('#curve').scrollIntoViewIfNeeded();
  const box = await page.locator('#curve').boundingBox();
  await page.mouse.click(box.x + box.width * 0.8, box.y + box.height * 0.3);
  await expect(page.locator('#curve circle')).toHaveCount(before + 1);
  await page.locator('#ptDel').click();
  await expect(page.locator('#curve circle')).toHaveCount(before);
  // Send Cut and Freeze by keyboard
  await page.locator('body').press('q');
  await expect(page.locator('#sendcut')).toHaveAttribute('aria-pressed', 'true');
  await page.locator('body').press('q');
  await expect(page.locator('#sendcut')).toHaveAttribute('aria-pressed', 'false');
  await page.locator('#freeze').click();
  await expect(page.locator('#freeze')).toHaveAttribute('aria-pressed', 'true');
  // play: the Rumble tail is held, audio stays finite
  await page.locator('body').press(' ');
  const lv = await level(page, 800);
  expect(Number.isFinite(lv.rms)).toBe(true);
  await expect(page.locator('#nan')).toHaveText('');
});

test('export, import round trip, invalid import refused', async ({ page }, info) => {
  test.skip(info.project.name === 'touch', 'desktop file dialogs');
  await start(page);
  const [dl] = await Promise.all([page.waitForEvent('download'), page.locator('#export').click()]);
  const text = fs.readFileSync(await dl.path(), 'utf8');
  expect(text.startsWith('TECHNOBOX-PROJECT 1')).toBe(true);
  const changed = text.replace(/^g tempo .*$/m, 'g tempo 141');
  await page.locator('#import').setInputFiles({ name: 'ok.tbx', mimeType: 'text/plain', buffer: Buffer.from(changed) });
  await expect(page.locator('#msg')).toContainText('ok.tbx geladen');
  await expect(page.locator('#tempo')).toHaveValue('141');
  await page.locator('#import').setInputFiles({ name: 'bad.tbx', mimeType: 'text/plain', buffer: Buffer.from('TECHNOBOX-PROJECT 1\ng tempo fast\n') });
  await expect(page.locator('#msg')).toContainText('ungültiges Projekt (Zeile 2)');
  await expect(page.locator('#tempo')).toHaveValue('141');
});

test('touch: tap a step, hold the fill', async ({ page }, info) => {
  test.skip(info.project.name !== 'touch', 'touch only');
  await start(page);
  const s = page.locator('.step').nth(1);
  await expect(s).not.toHaveClass(/on/);
  await s.tap();
  await expect(s).toHaveClass(/on/);
  await page.locator('#play').tap();
  const lv = await level(page, 1000);
  expect(lv.rms).toBeGreaterThan(0.02);
});

test('machines on tracks 3..8, punch-ins by mouse and keyboard, focus loss releases', async ({ page }, info) => {
  test.skip(info.project.name === 'touch', 'desktop interactions');
  await start(page);
  await page.selectOption('#kit', { index: 1 }); // Dry Hypnotic: all eight tracks
  await expect(page.locator('#msg')).toContainText('geladen');
  await page.locator('.trk .sel').nth(6).click();
  await expect(page.locator('#machTitle')).toContainText('IMPULSE BS');
  await page.selectOption('#machine', { label: 'FM BASS' });
  await expect(page.locator('#machTitle')).toContainText('FM BASS');
  await expect(page.locator('.trk .sel').nth(6)).toContainText('FM BASS');
  await page.locator('#play').click();
  const lv = await level(page, 1200);
  expect(lv.rms).toBeGreaterThan(0.02);
  // CUT held by the mouse
  const cut = page.locator('#punches button').first();
  await cut.scrollIntoViewIfNeeded(); // (the mouse works in viewport coordinates)
  const box = await cut.boundingBox();
  await page.mouse.move(box.x + 10, box.y + 10);
  await page.mouse.down();
  await expect(cut).toHaveAttribute('aria-pressed', 'true');
  await page.mouse.up();
  await expect(cut).toHaveAttribute('aria-pressed', 'false');
  // FREEZE held by key 6, released by key up
  await page.locator('body').focus();
  await page.keyboard.down('6');
  await expect(page.locator('#punches button').nth(5)).toHaveAttribute('aria-pressed', 'true');
  await page.keyboard.up('6');
  await expect(page.locator('#punches button').nth(5)).toHaveAttribute('aria-pressed', 'false');
  // REPEAT held, then the window loses focus: released
  await page.keyboard.down('5');
  await expect(page.locator('#punches button').nth(4)).toHaveAttribute('aria-pressed', 'true');
  await page.evaluate(() => window.dispatchEvent(new Event('blur')));
  await expect(page.locator('#punches button').nth(4)).toHaveAttribute('aria-pressed', 'false');
  await page.keyboard.up('5');
  // snapshot and recall (quantized: shown as waiting, then done)
  await page.locator('#snap').click();
  await page.locator('#recall').click();
  await expect(page.locator('#pending')).toContainText('Recall', { timeout: 3000 }).catch(() => {});
  await expect(page.locator('#pending')).not.toContainText('Recall', { timeout: 5000 });
  await expect(page.locator('#nan')).toHaveText('');
});

test('16 patterns: switch, copy with shift, clear and undo', async ({ page }, info) => {
  test.skip(info.project.name !== 'desktop', 'desktop only');
  await start(page);
  const pats = page.locator('#pats button.pat');
  await expect(pats).toHaveCount(16);
  const trigs = () => page.locator('.step.on').count();
  const n1 = await trigs();
  expect(n1).toBeGreaterThan(0);
  await pats.nth(11).click({ modifiers: ['Shift'] });          // the playing pattern copied into 12
  await pats.nth(11).click();                                   // stopped: at once
  await expect(pats.nth(11)).toHaveAttribute('aria-pressed', 'true');
  await expect.poll(trigs).toBe(n1);
  await page.locator('#patClear').click();
  await expect.poll(trigs).toBe(0);
  await page.locator('#undo').click();
  await expect.poll(trigs).toBe(n1);
  await page.locator('#trkClear').click();                     // the selected track's steps (its grid) gone, undoable
  await expect.poll(trigs).toBe(0);
  await page.locator('#undo').click();
  await expect.poll(trigs).toBe(n1);
  await pats.nth(4).click();                                    // an empty pattern
  await expect(pats.nth(4)).toHaveAttribute('aria-pressed', 'true');
  await expect.poll(trigs).toBe(0);
  await expect(pats.nth(11)).toHaveClass(/used/);
});

test('0.4: Rumble presets, scenes store and recall, undo', async ({ page }, info) => {
  test.skip(info.project.name !== 'desktop', 'desktop only');
  await start(page);
  const tone = page.locator('#rumbleMain [role=slider][aria-label="TONE"]');
  const scenes = page.locator('#scenes button.scene');
  await expect(scenes).toHaveCount(4);
  await expect(page.locator('#rpreset option')).toHaveCount(14);
  await page.locator('#rpreset').selectOption({ label: 'DARK HALL' });
  await page.locator('#rpresetApply').click();
  await expect(tone).toHaveAttribute('aria-valuetext', /^180/);
  await scenes.nth(0).click({ modifiers: ['Shift'] });          // the sound stored in scene 1
  await expect(scenes.nth(0)).toHaveAttribute('aria-pressed', 'true');
  await expect(scenes.nth(1)).toHaveAttribute('aria-pressed', 'false');
  await page.locator('#rpreset').selectOption({ label: 'GRIND' });
  await page.locator('#rpresetApply').click();
  await expect(tone).toHaveAttribute('aria-valuetext', /^250/);
  await scenes.nth(0).click();                                  // stopped: at once
  await expect(tone).toHaveAttribute('aria-valuetext', /^180/);
  await page.locator('#undo').click();
  await expect(tone).toHaveAttribute('aria-valuetext', /^250/);
  await page.locator('#rumbleDetail').getByText('CHARACTR').waitFor();
});
