// Exercise the distributed file:// reader in headless Chromium. No server or desktop APIs.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { access, mkdir, readFile, writeFile, mkdtemp } from 'node:fs/promises';
import { resolve, dirname, join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';

const workspace = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const root = resolve(workspace, '..');
const qa = join(workspace, 'internal/qa');
await mkdir(qa, { recursive: true });
const candidates = [process.env.CYDOC_BROWSER, 'C:/Program Files/Google/Chrome/Application/chrome.exe', 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe'].filter(Boolean);
let executable;
for (const candidate of candidates) if (await access(candidate).then(() => true, () => false)) { executable = candidate; break; }
if (!executable) throw new Error('Set CYDOC_BROWSER to a Chromium browser executable');
const profile = await mkdtemp(join(qa, 'browser-profile-'));
const browser = spawn(executable, ['--headless=new', '--disable-gpu', '--no-first-run', '--no-default-browser-check', '--disable-background-networking', '--disable-component-update', '--disable-sync', '--metrics-recording-only', '--remote-debugging-pipe', `--user-data-dir=${profile}`], { stdio: ['ignore', 'ignore', 'pipe', 'pipe', 'pipe'], windowsHide: true });
let counter = 0, buffer = '', stderr = '';
const pending = new Map(), errors = [], external = [], failures = [], checks = [];
browser.stderr.on('data', chunk => { stderr = (stderr + chunk).slice(-4000); });
browser.on('error', error => { for (const item of pending.values()) item.reject(error); });
browser.stdio[4].on('data', chunk => {
  buffer += chunk.toString();
  let boundary;
  while ((boundary = buffer.indexOf('\0')) >= 0) {
    const data = JSON.parse(buffer.slice(0, boundary)); buffer = buffer.slice(boundary + 1);
    if (data.id) {
      const item = pending.get(data.id); if (!item) continue;
      pending.delete(data.id); clearTimeout(item.timer);
      if (data.error) item.reject(new Error(JSON.stringify(data.error))); else item.resolve(data.result);
    } else {
      if (data.method === 'Runtime.exceptionThrown') errors.push(data.params.exceptionDetails);
      if (data.method === 'Network.requestWillBeSent' && /^https?:/.test(data.params.request.url)) external.push(data.params.request.url);
      if (data.method === 'Network.loadingFailed' && !data.params.canceled) failures.push(data.params.errorText);
    }
  }
});
function send(method, params = {}, sessionId) {
  return new Promise((resolve, reject) => {
    const id = ++counter;
    const timer = setTimeout(() => { pending.delete(id); reject(new Error(`CDP timeout: ${method}\n${stderr}`)); }, 15000);
    pending.set(id, { resolve, reject, timer });
    browser.stdio[3].write(JSON.stringify({ id, method, params, ...(sessionId ? { sessionId } : {}) }) + '\0');
  });
}
let session;
const cdp = (method, params) => send(method, params, session);
async function evaluate(expression) {
  const value = await cdp('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true });
  if (value.exceptionDetails) throw new Error(value.exceptionDetails.exception?.description || value.exceptionDetails.text);
  return value.result.value;
}
async function waitFor(expression) {
  return evaluate(`new Promise((resolve,reject)=>{const start=Date.now();const poll=()=>{if(${expression})resolve(true);else if(Date.now()-start>7000)reject(new Error(${JSON.stringify(expression)}));else setTimeout(poll,40)};poll()})`);
}
async function go(locale, id, anchor = '') {
  const route = `#/${locale}/${id}${anchor ? '/' + anchor : ''}`;
  await evaluate(`location.hash=${JSON.stringify(route)}`);
  const title = manifest.pages.find(page => page.id === id && page.locale === locale).title;
  await waitFor(`document.querySelector('main h1')?.textContent===${JSON.stringify(title)} && document.documentElement.lang===${JSON.stringify(locale)}`);
  if (anchor) assert.ok(await evaluate(`!!document.getElementById(${JSON.stringify(anchor)})`));
}
const key = async (key, code = key, modifiers = 0) => {
  const windowsVirtualKeyCode = key === 'Escape' ? 27 : key.toUpperCase().charCodeAt(0);
  await cdp('Input.dispatchKeyEvent', { type: 'rawKeyDown', key, code, modifiers, windowsVirtualKeyCode });
  await cdp('Input.dispatchKeyEvent', { type: 'keyUp', key, code, modifiers, windowsVirtualKeyCode });
};
const screenshot = async name => {
  await evaluate('new Promise(r=>requestAnimationFrame(()=>requestAnimationFrame(r)))');
  const shot = await cdp('Page.captureScreenshot', { format: 'png', captureBeyondViewport: false });
  await writeFile(join(qa, name + '.png'), Buffer.from(shot.data, 'base64'));
};
const manifest = JSON.parse(await readFile(join(root, 'Documentation/DocData/manifest.json'), 'utf8'));
try {
  const target = await send('Target.createTarget', { url: 'about:blank' });
  session = (await send('Target.attachToTarget', { targetId: target.targetId, flatten: true })).sessionId;
  await cdp('Page.enable'); await cdp('Runtime.enable'); await cdp('Network.enable');
  await cdp('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-reduced-motion', value: 'reduce' }] });
  await cdp('Network.setBlockedURLs', { urls: ['http://*', 'https://*'] });
  await cdp('Emulation.setDeviceMetricsOverride', { width: 1440, height: 1000, deviceScaleFactor: 1, mobile: false });
  await cdp('Page.navigate', { url: pathToFileURL(join(root, 'Documentation/Documentation.html')).href + '#/en/overview' });
  await waitFor(`!!document.querySelector('article.prose')`);
  const version = await send('Browser.getVersion');
  console.log(`Testing ${version.product} with file:// and HTTP(S) blocked.`);
  for (const width of [1440, 390]) {
    await cdp('Emulation.setDeviceMetricsOverride', { width, height: width === 390 ? 844 : 1000, deviceScaleFactor: 1, mobile: width === 390 });
    await cdp('Emulation.setTouchEmulationEnabled', { enabled: width === 390 });
    for (const locale of ['en', 'fr']) {
      for (const page of manifest.pages.filter(page => page.locale === locale)) {
        await go(locale, page.id);
        await evaluate('new Promise(r=>requestAnimationFrame(()=>requestAnimationFrame(r)))');
        assert.ok(await evaluate('document.documentElement.scrollWidth<=innerWidth+1'), `Horizontal overflow: ${width}/${locale}/${page.id}`);
        assert.equal(await evaluate(`document.querySelectorAll('.nav-tree [data-page]').length`), 7);
        assert.ok(await evaluate(`!!document.querySelector('.page-breadcrumb [aria-current="page"]')`));
        checks.push(`${width}/${locale}/${page.id}`);
      }
      if (width === 390) {
        await go(locale, 'forensics', 'choose-check');
        await evaluate(`document.querySelector('[data-cydoc-id="investigation-routes"]').scrollIntoView({block:'center'})`);
        await waitFor(`!!document.querySelector('.graph-text-view')`);
        await evaluate(`document.querySelector('.cy-graph .media-stage').scrollIntoView({block:'center'})`);
        await screenshot(`graph-${locale}-390`);
      }
      await go(locale, 'overview');
      await evaluate('scrollTo(0,0)');
      await screenshot(`overview-${locale}-${width}`);
    }
  }
  await cdp('Emulation.setDeviceMetricsOverride', { width: 1440, height: 1000, deviceScaleFactor: 1, mobile: false });
  await cdp('Emulation.setTouchEmulationEnabled', { enabled: false });
  for (const locale of ['en', 'fr']) {
    await go(locale, 'overview', 'first-analysis');
    await evaluate(`document.querySelector('.diagram-expand').click()`);
    assert.ok(await evaluate(`document.querySelector('.diagram-dialog').open`));
    assert.equal(await evaluate('document.fullscreenElement'), null);
    await screenshot(`diagram-${locale}`);
    await key('Escape');
    await waitFor(`!document.querySelector('.diagram-dialog').open`);
    assert.ok(await evaluate(`document.activeElement.classList.contains('diagram-expand')`));
    await evaluate(`document.querySelector('.pagination-next').click()`);
    await waitFor(`location.hash==='#/${locale}/forensics/file-structure'`);
    await evaluate(`document.querySelector('[data-cydoc-id="png-structure"]').scrollIntoView({block:'center'})`);
    await waitFor(`!!document.querySelector('.cy-image img')`);
    await waitFor(`[...document.querySelectorAll('.cy-image img')].every(img=>img.complete&&img.naturalWidth>0)`);
    await evaluate(`document.querySelector('.cy-image [data-action="expand"]').click()`);
    assert.equal(await evaluate('document.fullscreenElement'), null);
    await key('Escape');
    await evaluate(`document.querySelector('[data-cydoc-id="investigation-routes"]').scrollIntoView({block:'center'})`);
    await waitFor(`!!document.querySelector('.graph-text-view')`);
    await evaluate(`document.querySelector('.graph-text-view').open=true`);
    await waitFor(`document.querySelectorAll('.graph-node-list>li').length===5`);
    const search = locale === 'fr' ? 'Autre version' : 'Another version';
    await evaluate(`{const input=document.querySelector('[data-graph-search]');input.value=${JSON.stringify(search)};input.dispatchEvent(new Event('input',{bubbles:true}));}`);
    assert.ok(await evaluate(`!!document.querySelector('[data-locate-node="reference"]')`));
    await evaluate(`document.querySelector('[data-locate-node="reference"]').click()`);
    assert.ok(await evaluate(`document.querySelector('[data-node="reference"]').getAttribute('aria-pressed')==='true'`));
    await evaluate(`document.querySelector('.cy-graph .media-stage').scrollIntoView({block:'center'})`);
    await screenshot(`graph-${locale}`);
    await evaluate(`document.querySelector('[data-graph="explore"]').click()`);
    assert.ok(await evaluate(`document.querySelector('.cy-graph').classList.contains('is-exploring')`));
    await key('Escape');
    assert.ok(await evaluate(`!document.querySelector('.cy-graph').classList.contains('is-exploring')`));
    await evaluate(`document.querySelector('.graph-node-list>li a').click()`);
    await waitFor(`location.hash==='#/${locale}/investigation/compare-reference'`);
    await go(locale, 'vision', 'local-models');
    await key('k', 'KeyK', 2);
    await waitFor(`document.querySelector('#documentation-search').open`);
    await evaluate(`{const input=document.querySelector('.search-form input');input.value='glslang';input.dispatchEvent(new Event('input',{bubbles:true}));}`);
    await waitFor(`!!document.querySelector('#search-results a[href="#/${locale}/investigation/custom-shader"]')`);
    await evaluate(`document.querySelector('#search-results a[href="#/${locale}/investigation/custom-shader"]').click()`);
    await waitFor(`location.hash==='#/${locale}/investigation/custom-shader'`);
    assert.ok(await evaluate(`!!document.getElementById('custom-shader')`));
    const other = locale === 'fr' ? 'en' : 'fr';
    await evaluate(`{const select=document.querySelector('.locale-control select');select.value='${other}';select.dispatchEvent(new Event('change',{bubbles:true}));}`);
    await waitFor(`location.hash==='#/${other}/investigation/custom-shader' && document.documentElement.lang==='${other}'`);
    checks.push(`${locale}: image, diagram/Escape/focus, learning path, graph/text/links, search/section, locale/anchor`);
  }
  await go('fr', 'overview');
  await evaluate(`document.querySelector('[data-set-theme="light"]').click();scrollTo(0,0)`);
  await screenshot('overview-fr-light');
  await go('en', 'overview');
  await evaluate(`document.querySelector('[data-set-theme="dark"]').click();scrollTo(0,700)`);
  const before = await evaluate('scrollY');
  await go('en', 'case-reports'); await go('en', 'overview');
  await waitFor(`Math.abs(scrollY-${before})<12`);
  checks.push('Reading position restored; light/dark themes');
  assert.deepEqual(external, [], 'Remote resource requested');
  assert.deepEqual(failures, [], 'Local resource failed');
  assert.deepEqual(errors, [], 'Browser JavaScript exception');
  await writeFile(join(qa, 'browser-results.json'), JSON.stringify({ browser: version.product, protocol: 'file:', externalRequests: external, failures, errors, checks }, null, 2));
  console.log(`Passed ${checks.length} page/layout and interaction checks. Screenshots: ${qa}`);
} catch (error) {
  await screenshot('failure').catch(() => {});
  console.error(JSON.stringify({ errors, external, failures, checks }, null, 2));
  throw error;
} finally {
  await send('Browser.close').catch(() => browser.kill());
  for (const item of pending.values()) clearTimeout(item.timer);
  browser.stdio[3].destroy(); browser.stdio[4].destroy();
}
