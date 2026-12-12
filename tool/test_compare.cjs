// Optional browser integration check. Use a fresh browser context and a loopback fixture.
'use strict';
const assert = require('node:assert/strict');
const {spawn} = require('node:child_process');
const {createInterface} = require('node:readline');
const {chromium} = require('playwright');

async function check(page) {
  const errors = [], requests = [];
  page.on('pageerror', e => errors.push(e.message));
  page.on('request', req => {
    if (req.url().startsWith('http')) requests.push(new URL(req.url()).pathname);
  });
  const rows = () => page.locator('#changed-settings tr').allInnerTexts();
  const images = page.locator('#samples img');
  const choose = async (index, width, height) => {
    const data = await page.evaluate(([w, h]) => {
      const canvas = document.createElement('canvas');
      canvas.width = w; canvas.height = h;
      const ctx = canvas.getContext('2d');
      ctx.fillStyle = '#85c4af'; ctx.fillRect(0, 0, w, h);
      ctx.fillStyle = '#18312e'; ctx.fillRect(w/3, h/3, w/3, h/3);
      return canvas.toDataURL().split(',')[1];
    }, [width, height]);
    await page.locator('#samples input').nth(index).setInputFiles({
      name:'fixture-' + index + '.png', mimeType:'image/png', buffer:Buffer.from(data, 'base64')
    });
    await images.nth(index).waitFor();
  };
  const recipes = page.locator('.recipe');
  const imported = await page.evaluate(() => ({
    ...recipes[0].recipe, id:'fixture', name:'样本配方',
    parameters:Object.fromEntries(fields.map(f => [f.key, f.high]))
  }));
  await page.locator('#recipe-files').setInputFiles({
    name:'fixture.a7look', mimeType:'application/json', buffer:Buffer.from(JSON.stringify(imported))
  });
  await recipes.filter({hasText:'样本配方'}).waitFor();
  await recipes.first().locator('button').click();
  await page.fill('#param-contrast', '-2');
  await page.fill('#param-grain', '3');
  const before = await page.evaluate(() => JSON.stringify(recipes));
  requests.length = 0;
  await page.click('#compare');
  assert.deepEqual(await rows(), ['对比度\t0\t-2', '颗粒\t0\t3']);
  assert.match(await page.inputValue('#look-b'), /未应用草稿/);
  await page.selectOption('#look-b', {label:'样本配方 · fixture'});
  assert.equal((await rows()).length, 16);
  assert.equal((await rows()).at(-1), '暗角\t0\t+9');
  await page.keyboard.press('Escape');
  await recipes.nth(0).locator('input').check();
  await recipes.nth(1).locator('input').check();
  await page.click('#compare');
  assert.deepEqual(await rows(), []);
  assert.equal(await page.textContent('#base-a'), 'FL');
  assert.equal(await page.textContent('#base-b'), 'FL2');
  assert.match(await page.textContent('#differences'), /基础配色不同/);

  await choose(0, 480, 320);
  await choose(1, 240, 360);
  for (const width of [1280, 375]) {
    await page.setViewportSize({width, height:800});
    const [a, b] = await images.evaluateAll(imgs => imgs.map(img => {
      const {width, height, y} = img.getBoundingClientRect();
      return [width, height, y, getComputedStyle(img).objectFit];
    }));
    assert.deepEqual(a, b);
    assert.ok(Math.abs(a[0]/a[1] - 1.5) < 0.01);
    assert.equal(a[3], 'contain');
    assert.ok(await page.locator('#comparison').evaluate(d => d.scrollWidth <= d.clientWidth));
  }
  await page.check('#crop');
  assert.deepEqual(await images.evaluateAll(imgs => imgs.map(img => getComputedStyle(img).objectFit)), ['cover', 'cover']);
  await page.locator('#samples input').first().setInputFiles({
    name:'broken.png', mimeType:'image/png', buffer:Buffer.from('invalid')
  });
  await page.locator('#samples .error').first().waitFor();
  assert.equal(await images.count(), 2);
  await page.selectOption('#look-a', {index:3});
  assert.equal(await images.count(), 1);
  assert.match(await images.first().getAttribute('alt'), /B 自选样片/);
  await page.getByRole('button', {name:'关闭', exact:true}).click();
  await images.first().waitFor({state:'detached'});
  assert.equal(await page.inputValue('#param-contrast'), '-2');
  assert.equal(await page.locator('.recipe input:checked').count(), 2);
  await page.fill('#param-grain', '10');
  await page.click('#compare');
  assert.ok(await page.isVisible('#draft-warning'));
  assert.equal(await images.count(), 0);
  await page.keyboard.press('Escape');
  assert.equal(await page.inputValue('#param-grain'), '10');
  assert.equal(await page.evaluate(() => JSON.stringify(recipes)), before);
  assert.deepEqual(requests, []);
  assert.deepEqual(errors, []);
}

async function main() {
  const server = spawn(process.env.PYTHON || 'python3', ['-B', '-u', '-c', `
import app
app.discover_cards = lambda: []
app.dependencies = lambda: {}
with app.AppServer(('127.0.0.1', 0)) as server:
    print(server.origin + '/#' + server.token)
    server.serve_forever()
`], {cwd:__dirname, stdio:['ignore', 'pipe', 'inherit']});
  try {
    const lines = createInterface({input:server.stdout});
    const {value:url} = await lines[Symbol.asyncIterator]().next();
    assert.ok(url, 'Loopback fixture failed to start');
    const browser = await chromium.launch({channel:process.env.CHROME_CHANNEL});
    try {
      const page = await browser.newPage();
      page.setDefaultTimeout(5000);
      await page.goto(url);
      await page.locator('.recipe').first().waitFor();
      await check(page);
      console.log('Creative Look comparison passed');
    } finally { await browser.close(); }
  } finally { server.kill(); }
}

main().catch(error => { console.error(error); process.exitCode = 1; });
