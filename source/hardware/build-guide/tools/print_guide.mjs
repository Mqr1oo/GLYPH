// Prints out/guide.html to PDF (A4 landscape) and, with --png, one preview
// image per page into out/preview/.
//   node tools/print_guide.mjs <puppeteer-core dir> <chrome exe> [--png]
import { createRequire } from 'node:module';
import { mkdirSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const [pptrDir, chromeExe, ...flags] = process.argv.slice(2);
const require = createRequire(join(pptrDir, 'package.json'));
const puppeteer = require(pptrDir);
const root = join(dirname(fileURLToPath(import.meta.url)), '..');
const html = pathToFileURL(join(root, 'out', 'guide.html')).href;

const browser = await puppeteer.launch({ executablePath: chromeExe, headless: true, args: ['--no-sandbox'] });
const page = await browser.newPage();
await page.setViewport({ width: 1123, height: 794, deviceScaleFactor: 1 });
await page.goto(html, { waitUntil: 'networkidle0', timeout: 60000 });
await page.evaluate(() => document.fonts.ready);
console.log('font:', await page.evaluate(() => document.fonts.check('900 20px Nunito') ? 'Nunito' : 'fallback'));

if (flags.includes('--png')) {
  const out = join(root, 'out', 'preview');
  mkdirSync(out, { recursive: true });
  await page.setViewport({ width: 1123, height: 794, deviceScaleFactor: 1.4 });
  const n = await page.$$eval('.page', (els) => els.length);
  for (let i = 0; i < n; i++) {
    const el = (await page.$$('.page'))[i];
    await el.screenshot({ path: join(out, `p${String(i + 1).padStart(2, '0')}.png`) });
  }
  console.log('previews', n);
}
await page.pdf({ path: join(root, 'out', 'GLYPH-build-guide.pdf'), width: '297mm', height: '210mm', printBackground: true, preferCSSPageSize: true });
console.log('pdf written');
await browser.close();
