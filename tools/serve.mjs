// SPDX-License-Identifier: MPL-2.0
// A static preview server for build/web-dist (no dependencies): node tools/serve.mjs DIR PORT [BASEPATH]
// BASEPATH (e.g. /technobox/) serves the app under a sub-path, as GitHub Pages does.
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
const [dir = 'build/web-dist', port = '8080', base = '/'] = process.argv.slice(2);
const root = path.resolve(dir);
const MIME = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.css': 'text/css; charset=utf-8',
  '.wasm': 'application/wasm', '.json': 'application/json', '.tbx': 'text/plain; charset=utf-8', '.wav': 'audio/wav' };
http.createServer((req, res) => {
  let u;
  try { u = decodeURIComponent(new URL(req.url, 'http://x').pathname); } catch { res.writeHead(400); res.end(); return; }
  if (!u.startsWith(base)) { res.writeHead(404); res.end('not found'); return; }
  u = u.slice(base.length - 1);
  let f = path.join(root, u);
  if (f !== root && !f.startsWith(root + path.sep)) { res.writeHead(403); res.end(); return; }
  if (fs.existsSync(f) && fs.statSync(f).isDirectory()) f = path.join(f, 'index.html');
  fs.readFile(f, (err, data) => {
    if (err) { res.writeHead(404); res.end('not found'); return; }
    res.writeHead(200, { 'Content-Type': MIME[path.extname(f)] || 'application/octet-stream', 'Cache-Control': 'no-cache' });
    res.end(data);
  });
}).listen(Number(port), '127.0.0.1', () => console.log(`serving ${root} at http://127.0.0.1:${port}${base}`));
