import { readFile, realpath } from 'node:fs/promises';
import { relative, resolve, sep, isAbsolute } from 'node:path';
import { inflateSync } from 'node:zlib';
import { validate } from './model.mjs';

export const catalogDirectory = new URL('../../assets/catalog/',import.meta.url);
export async function readCatalog(path = new URL('catalog.json',catalogDirectory)) {
  const catalog = JSON.parse(await readFile(path,'utf8'));
  if (catalog.schema!==2 || !Array.isArray(catalog.items)) throw Error('Expected DarkCraft catalog schema 2 items');
  const ids = new Set();
  for (const item of catalog.items) {
    if (!Number.isSafeInteger(item.id) || ids.has(item.id) || typeof item.name!=='string')
      throw Error('Invalid or duplicate catalog item ID '+item.id);
    ids.add(item.id);
  }
  return catalog.items;
}
export async function contained(root, path) {
  const full = await realpath(resolve(root,path));
  const fromRoot = relative(root,full);
  if (!fromRoot || fromRoot==='..' || fromRoot.startsWith('..'+sep) || isAbsolute(fromRoot))
    throw Error('Path escapes package: '+path);
  return full;
}

export function crc32(bytes) {
  let crc = 0xffffffff;
  for (const byte of bytes) {
    crc ^= byte;
    for (let bit=0;bit<8;bit++) crc = (crc>>>1)^((crc&1)?0xedb88320:0);
  }
  return (crc^0xffffffff)>>>0;
}
const signature = Buffer.from([137,80,78,71,13,10,26,10]);
const samples = {0:1,2:3,3:1,4:2,6:4};
const depths = {0:[1,2,4,8,16],2:[8,16],3:[1,2,4,8],4:[8,16],6:[8,16]};
export function checkPNG(data) {
  function assert(ok,message) { if (!ok) throw Error(message); }
  assert(data.subarray(0,8).equals(signature),'expected PNG signature');
  let depth, color, interlace, hasHeader=false, hasPalette=false, ended=false, dataEnded=false;
  const image = [];
  for (let start=8; start<data.length;) {
    assert(start+12<=data.length,'truncated PNG chunk');
    const length = data.readUInt32BE(start);
    const end = start+8+length;
    assert(end+4<=data.length,'truncated PNG payload');
    const type = data.toString('ascii',start+4,start+8);
    const bytes = data.subarray(start+8,end);
    assert(/^[A-Za-z]{4}$/.test(type) && crc32(data.subarray(start+4,end))===data.readUInt32BE(end),'invalid PNG chunk or checksum');
    assert(hasHeader || type==='IHDR','PNG must start with IHDR');
    if (image.length && type!=='IDAT') dataEnded=true;
    switch(type) {
      case 'IHDR':
        assert(!hasHeader && length===13 && bytes.readUInt32BE(0)===96 && bytes.readUInt32BE(4)===64,'texture must be 96 × 64');
        [depth,color,,,interlace] = bytes.subarray(8);
        assert(depths[color]?.includes(depth) && bytes[10]===0 && bytes[11]===0 && interlace<=1,'unsupported PNG encoding');
        hasHeader=true;
        break;
      case 'PLTE':
        assert(!hasPalette && !image.length && color!==0 && color!==4 && length>0 && length%3===0 &&
          length<=3*(color===3?2**depth:256),'invalid PNG palette');
        hasPalette=true;
        break;
      case 'IDAT':
        assert(!dataEnded && (color!==3 || hasPalette),'invalid PNG data order');
        image.push(bytes);
        break;
      case 'IEND':
        assert(length===0 && end+4===data.length && image.length,'invalid PNG end');
        ended=true;
        break;
      default:
        assert(type[0]===type[0].toLowerCase(),'unknown critical PNG chunk '+type);
    }
    start=end+4;
  }
  assert(ended,'PNG missing IEND');
  const passes = interlace ? [[0,0,8,8],[4,0,8,8],[0,4,4,8],[2,0,4,4],[0,2,2,4],[1,0,2,2],[0,1,1,2]] : [[0,0,1,1]];
  const rows = passes.map(([x,y,dx,dy]) => [
    Math.ceil(Math.ceil((96-x)/dx)*samples[color]*depth/8)+1,Math.ceil((64-y)/dy)
  ]);
  const size = rows.reduce((n,[stride,count]) => n+stride*count,0);
  const pixels = inflateSync(Buffer.concat(image),{maxOutputLength:size});
  assert(pixels.length===size,'invalid PNG scanline size');
  let at=0;
  for (const [stride,count] of rows) {
    for (let row=0;row<count;row++,at+=stride) assert(pixels[at]<=4,'invalid PNG row filter');
  }
}
export async function loadPack(directory,items) {
  const root = await realpath(directory);
  const pack = JSON.parse(await readFile(await contained(root,'mob.json'),'utf8'));
  validate(pack,items);
  await Promise.all(pack.textures.map(async texture => {
    try {
      checkPNG(await readFile(await contained(root,texture.path)));
    } catch (error) {
      throw Error(texture.path+': '+error.message);
    }
  }));
  return pack;
}
