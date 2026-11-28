import assert from 'node:assert/strict';
import { readFile, stat } from 'node:fs/promises';
import { resolve, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const workspace = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const root = resolve(workspace, '..');
const json = async path => JSON.parse(await readFile(path, 'utf8'));
const anchors = page => [...page.headings.map(item => item.id), ...(page.anchors || [])];
const sorted = items => [...items].sort();

export async function verify() {
  const manifest = await json(join(root, 'Documentation/DocData/manifest.json'));
  const config = await json(join(workspace, 'cydoc.config.json'));
  const compatibility = await json(join(workspace, 'compatibility.json'));
  const lock = await json(join(workspace, 'cydoc.lock.json'));
  assert.deepEqual(await json(join(root, 'Documentation/DocData/cydoc-version.json')), lock);
  assert.equal(manifest.version, config.version);
  assert.equal(manifest.defaultLocale, 'en');
  assert.deepEqual(manifest.locales.map(item => item.code), ['en', 'fr']);
  const pages = new Map(manifest.pages.map(page => [`${page.locale}/${page.id}`, page]));
  assert.equal(pages.size, manifest.pages.length, 'Duplicate page/locale');
  const originals = manifest.pages.filter(page => page.locale === 'en');
  assert.deepEqual(sorted(originals.map(page => page.id)), sorted(manifest.pages.filter(page => page.locale === 'fr').map(page => page.id)));
  for (const en of originals) {
    const fr = pages.get(`fr/${en.id}`);
    assert.ok(en.text.trim() && fr.text.trim(), `Empty translation: ${en.id}`);
    assert.notEqual(en.text, fr.text, `Copied translation: ${en.id}`);
    assert.equal(String(fr.sourceRevision), String(en.revision), `Outdated translation: ${en.id}`);
    assert.deepEqual(sorted(anchors(en)), sorted(anchors(fr)), `Anchor parity: ${en.id}`);
    for (const field of ['parent', 'previous', 'next', 'order', 'kind']) assert.equal(en[field], fr[field], `${field}: ${en.id}`);
    const media = page => [...page.html.matchAll(/data-cydoc-id="([^"]+)"/g)].map(match => match[1]);
    assert.deepEqual(media(en), media(fr), `Media parity: ${en.id}`);
  }
  for (const locale of compatibility.locales) {
    for (const [id, contract] of Object.entries(compatibility.pages)) {
      const page = pages.get(`${locale}/${id}`);
      assert.ok(page, `Lost public page: ${locale}/${id}`);
      for (const anchor of contract.anchors) assert.ok(anchors(page).includes(anchor), `Lost public anchor: ${locale}/${id}/${anchor}`);
      for (const media of contract.media || []) assert.ok(page.html.includes(`data-cydoc-id="${media}"`), `Lost media: ${media}`);
    }
  }
  const checkRoute = route => {
    const [locale, id, ...parts] = route.split('?')[0].slice(2).split('/').map(decodeURIComponent);
    const page = pages.get(`${locale}/${id}`);
    assert.ok(page, `Broken route: ${route}`);
    if (parts.length) assert.ok(anchors(page).includes(parts.join('/')), `Broken anchor: ${route}`);
  };
  for (const page of manifest.pages) {
    assert.equal(page.kind, 'guide', `Explanatory page hidden from guide search: ${page.id}`);
    assert.ok(!/docai|translation-report/i.test(page.id), `Internal page leaked: ${page.id}`);
    assert.ok(!/Documentation integration notes for coding assistants|build\.mjs|9837f81/.test(page.text), `Internal instructions leaked: ${page.id}`);
    for (const link of page.links || []) if (link.startsWith('#/')) checkRoute(link);
    for (const asset of page.assets || []) assert.ok((await stat(join(root, 'Documentation/DocData', asset))).isFile());
  }
  for (const file of ['README.md', 'README.fr.md', 'app/README.md', 'ui/README.md', '.CyDocBuild/README.md', '.CyDocBuild/README.fr.md']) {
    const text = await readFile(join(root, file), 'utf8');
    for (const match of text.matchAll(/(?:\]\(|href=")([^\s)"]+)/g)) {
      const href = match[1];
      if (/^(?:https?:|#|mailto:)/.test(href)) continue;
      const [path, hash] = href.split('#');
      assert.ok((await stat(resolve(dirname(join(root, file)), decodeURIComponent(path)))).isFile(), `Missing README target: ${file} → ${href}`);
      if (path.endsWith('Documentation.html') && hash?.startsWith('/')) checkRoute('#' + hash);
    }
  }
  const html = await readFile(join(root, 'Documentation/Documentation.html'), 'utf8');
  assert.ok(!/type="module"|(?:src|href)="https?:\/\//.test(html), 'Offline bootstrap must stay local/classic');
  for (const match of html.matchAll(/(?:src|href)="(DocData\/[^"#]+)"/g)) assert.ok((await stat(join(root, 'Documentation', match[1]))).isFile());
  for (const module of config.modules) assert.ok((await stat(join(root, `Documentation/DocData/media-${module}.js`))).isFile());
  assert.deepEqual(config.modules, ['image', 'graph']);
  const desktop = await readFile(join(root, 'app/src/desktop.cpp'), 'utf8');
  assert.ok(desktop.includes('UrlCreateFromPathW') && desktop.includes('#/fr/overview') && desktop.includes('#/en/overview'));
  assert.ok((await readFile(join(root, 'app/copy_data.cmake'), 'utf8')).includes('${ENGINE_DATA}/Documentation'));
  assert.ok((await readFile(join(root, 'app/CMakeLists.txt'), 'utf8')).includes('${engine_data}/Documentation'));
  console.log(`Verified ${originals.length} pages per language, public routes/anchors, README links, assets, offline bootstrap and help/package contracts.`);
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) await verify();
