import { readFile, writeFile, copyFile } from 'node:fs/promises';
import { spawnSync } from 'node:child_process';
import { resolve, dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { verify } from './verify.mjs';

const workspace = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const root = resolve(workspace, '..');
const lock = JSON.parse(await readFile(join(workspace, 'cydoc.lock.json'), 'utf8'));
const command = process.argv[2] || 'build';
if (!['build', 'check'].includes(command)) throw new Error('Expected build or check');
if (Number(process.versions.node.split('.')[0]) < 22) throw new Error('Node.js 22 or newer is required');
if (!process.env.CYDOC_SOURCE_DIR) throw new Error('Set CYDOC_SOURCE_DIR to the built CyDoc checkout');
const source = resolve(process.env.CYDOC_SOURCE_DIR);
const pkg = JSON.parse(await readFile(join(source, 'package.json'), 'utf8'));
const revision = spawnSync('git', ['-c', `safe.directory=${source.replaceAll('\\', '/')}`, '-C', source, 'rev-parse', 'HEAD'], { encoding: 'utf8', windowsHide: true });
if (pkg.name !== 'cydoc' || pkg.version !== lock.version || revision.status !== 0 || revision.stdout.trim() !== lock.commit)
  throw new Error(`Use CyDoc ${lock.version} at ${lock.commit}`);
const result = spawnSync(process.execPath, [join(source, 'tools/cli.mjs'), command, join(workspace, 'cydoc.config.json')], { cwd: root, stdio: 'inherit', windowsHide: true });
if (result.error) throw result.error;
if (result.status !== 0) process.exit(result.status || 1);
const output = join(root, 'Documentation');
await copyFile(join(source, 'LICENSE'), join(output, 'DocData/CyDoc-LICENSE.txt'));
await writeFile(join(output, 'DocData/cydoc-version.json'), JSON.stringify(lock, null, 2) + '\n');
// Preserve the upstream bootstrap and reader; specialize only document metadata.
const htmlPath = join(output, 'Documentation.html');
const html = (await readFile(htmlPath, 'utf8'))
  .replace('<html lang="fr">', '<html lang="en">')
  .replace(/<title>[^<]*<\/title>/, '<title>CyImageLab — User manual / Manuel utilisateur</title>')
  .replace(/<meta name="description" content="[^"]*">/, '<meta name="description" content="CyImageLab user manual in English and French: image investigation, comparisons, reports and troubleshooting.">')
  .replace(/<noscript>.*?<\/noscript>/s, '<noscript>Enable JavaScript to read the manual. Activez JavaScript pour lire le manuel.</noscript>');
await writeFile(htmlPath, html);
await verify();
