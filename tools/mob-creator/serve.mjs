import { createServer } from 'node:http';
import { readFile, realpath } from 'node:fs/promises';
import { extname } from 'node:path';
import { fileURLToPath } from 'node:url';
import { contained, catalogDirectory } from './io.mjs';

const tool = await realpath(fileURLToPath(new URL('.',import.meta.url)));
const catalog = await realpath(fileURLToPath(catalogDirectory));
const port = Number(process.argv[2] ?? 8765);
if (!Number.isInteger(port) || port<1 || port>65535) throw Error('Expected TCP port 1–65535');
const types = {'.html':'text/html; charset=utf-8','.css':'text/css; charset=utf-8','.mjs':'text/javascript; charset=utf-8','.json':'application/json','.png':'image/png'};
const pages = new Set(['index.html','style.css','editor.mjs','model.mjs','preview.mjs']);

createServer(async (req,res) => {
  try {
    if (req.method!=='GET') { res.writeHead(405).end(); return; }
    const path = new URL(req.url,'http://localhost').pathname.slice(1) || 'index.html';
    const fromCatalog = path.startsWith('catalog/');
    const file = fromCatalog ? path.slice(8) : path;
    const allowed = fromCatalog ? file==='catalog.json' || /^textures\/[a-z0-9_-]+\.png$/.test(file)
      : pages.has(file) || /^samples\/[a-z0-9_-]+\/(mob\.json|[a-z0-9_-]+\.png)$/.test(file);
    if (!allowed) { res.writeHead(404).end(); return; }
    const bytes = await readFile(await contained(fromCatalog?catalog:tool,file));
    res.writeHead(200,{'Content-Type':types[extname(file)],'X-Content-Type-Options':'nosniff','Cache-Control':'no-store'}).end(bytes);
  } catch {
    res.writeHead(404).end();
  }
}).listen(port,'127.0.0.1',() => console.log('DarkCraft Mob Creator: http://127.0.0.1:'+port));
