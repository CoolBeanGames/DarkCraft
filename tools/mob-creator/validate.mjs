import { loadPack, readCatalog } from './io.mjs';

const args = process.argv.slice(2);
try {
  const catalogAt = args.indexOf('--catalog');
  let catalogPath;
  if (catalogAt>=0) {
    catalogPath = args[catalogAt+1];
    if (!catalogPath) throw Error('--catalog needs a schema 2 catalog.json path');
    args.splice(catalogAt,2);
  }
  if (!args.length) throw Error('Usage: node validate.mjs [--catalog path/to/catalog.json] PACK_DIRECTORY [...]');
  const items = await readCatalog(catalogPath);
  for (const path of args) {
    try {
      const pack = await loadPack(path,items);
      console.log('Valid '+pack.id+' ('+pack.parts.length+' parts): '+path);
    } catch (error) {
      console.error(path+': '+error.message);
      process.exitCode = 1;
    }
  }
} catch (error) {
  console.error(error.message);
  process.exitCode = 1;
}
