import {readFile,realpath,stat} from 'node:fs/promises';
import {inflateSync} from 'node:zlib';
import {fileURLToPath} from 'node:url';
import {isAbsolute,relative,resolve,sep} from 'node:path';
import {inspectFiles,readPng,unzip} from './package.mjs';
import {packagePath,validate} from './model.mjs';

function verifyPixels(bytes,atlas) {
    const {color,depth,interlace,width,height,chunks} = readPng(bytes,atlas);
    const channels = {0:1,2:3,3:1,4:2,6:4}[color];
    const passes = interlace ? [[0,0,8,8],[4,0,8,8],[0,4,4,8],[2,0,4,4],
        [0,2,2,4],[1,0,2,2],[0,1,1,2]] : [[0,0,1,1]];
    const rows = passes.map(([x,y,dx,dy]) => [
        Math.ceil(Math.max(0,width-x)/dx),Math.ceil(Math.max(0,height-y)/dy)
    ]).filter(([w,h]) => w && h).map(([w,h]) => [1+Math.ceil(w*channels*depth/8),h]);
    const length = rows.reduce((total,[stride,h]) => total+stride*h,0);
    if (length > 128*1024*1024) throw Error('PNG exceeds validator decoded size limit.');
    const pixels = inflateSync(Buffer.concat(chunks),{maxOutputLength:length});
    if (pixels.length !== length) throw Error('PNG scanline length mismatch.');
    let offset = 0;
    for (const [stride,h] of rows) for (let y=0;y<h;y++,offset+=stride)
        if (pixels[offset]>4) throw Error('Invalid PNG scanline filter.');
}

export async function validatePack(path,catalog) {
    const root = await realpath(path);
    let files;
    if ((await stat(root)).isDirectory()) {
        async function readInside(name) {
            if (!packagePath(name)) throw Error('Invalid package path '+name);
            const file = await realpath(resolve(root,name));
            const rel = relative(root,file);
            if (!rel || isAbsolute(rel) || rel==='..' || rel.startsWith('..'+sep))
                throw Error('Path escapes package: '+name);
            return readFile(file);
        }
        const raw = await readInside('block.json');
        const model = validate(JSON.parse(raw),catalog);
        const names = [...model.textures.map(t => t.path),...(model.preview ? [model.preview] : [])];
        files = new Map([['block.json',raw],...await Promise.all(names.map(async name => [name,await readInside(name)]))]);
    } else files = unzip(await readFile(root));
    const result = inspectFiles(files,catalog);
    for (const [name,bytes] of files) {
        if (name === result.model.preview || result.model.textures.some(t => t.path === name)) {
            try { verifyPixels(bytes,name !== result.model.preview); }
            catch (error) { throw Error(name+' — '+error.message); }
        }
    }
    return result;
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
    try {
        const [, , path, catalogPath, ...extra] = process.argv;
        if (!path || extra.length) throw Error('Usage: node validate.mjs <pack folder or editor ZIP> [catalog.json]');
        const catalog = catalogPath ? JSON.parse(await readFile(catalogPath)) : undefined;
        const {model} = await validatePack(path,catalog);
        console.log(model.key+' — valid ('+model.parts.length+' cuboids, '+model.ports.length+' ports)');
    } catch (error) {
        console.error(error.message);
        process.exitCode = 1;
    }
}
