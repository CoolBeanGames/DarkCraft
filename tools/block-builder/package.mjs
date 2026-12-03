import {manifest,packagePath,validate} from './model.mjs';

const encoder = new TextEncoder(), decoder = new TextDecoder('utf-8',{fatal:true});
const crcTable = Uint32Array.from({length:256},(_,i) => {
    for (let j=0;j<8;j++) i = (i>>>1)^((i&1) ? 0xedb88320 : 0);
    return i;
});
export function crc32(bytes) {
    let crc = 0xffffffff;
    for (const b of bytes) crc = (crc>>>8)^crcTable[(crc^b)&255];
    return (crc^0xffffffff)>>>0;
}
const view = bytes => new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);
const check = (ok,message) => { if (!ok) throw Error(message); };

export function readPng(bytes, atlas = true) {
    const sig = [137,80,78,71,13,10,26,10];
    check(bytes.length>=45 && sig.every((n,i) => bytes[i]===n),'Expected a PNG.');
    const data = view(bytes);
    let head, ended = false;
    const chunks = [];
    for (let offset=8;offset+12<=bytes.length;) {
        const size = data.getUint32(offset), end = offset+12+size;
        check(end<=bytes.length,'Truncated PNG chunk.');
        const name = decoder.decode(bytes.subarray(offset+4,offset+8));
        check(crc32(bytes.subarray(offset+4,end-4))===data.getUint32(end-4),'PNG checksum failed.');
        if (offset===8) {
            check(name==='IHDR' && size===13,'Missing PNG header.');
            const width = data.getUint32(offset+8), height = data.getUint32(offset+12);
            const [depth,color,compression,filter,interlace] = bytes.subarray(offset+16,offset+21);
            const bitDepths = {0:[1,2,4,8,16],2:[8,16],3:[1,2,4,8],4:[8,16],6:[8,16]};
            check(width && height && (!atlas || (width===96 && height===64)),
                'Texture must be 96 × 64 pixels.');
            check(bitDepths[color]?.includes(depth) && compression===0 && filter===0 &&
                interlace<=1,'Unsupported PNG header.');
            head = {width,height,depth,color,interlace};
        } else check(name!=='IHDR','Duplicate PNG header.');
        if (name==='IDAT') chunks.push(bytes.subarray(offset+8,end-4));
        if (name==='IEND') {
            ended = size===0 && end===bytes.length;
            break;
        }
        offset = end;
    }
    check(head && chunks.length && ended,'Incomplete PNG.');
    return {...head,chunks};
}

export async function imageFrom(bytes) {
    readPng(bytes);
    return createImageBitmap(new Blob([bytes],{type:'image/png'}));
}

export function packFiles(model,textures,catalog,preview) {
    const json = manifest(model), files = new Map();
    delete json.preview;
    if (preview) {
        readPng(preview,false);
        json.preview = 'preview.png';
        files.set(json.preview,preview);
    }
    validate(json,catalog);
    for (const {id,path} of json.textures) {
        const bytes = textures.get(id);
        check(bytes,'Missing ' + path);
        readPng(bytes);
        files.set(path,bytes);
    }
    files.set('block.json',encoder.encode(JSON.stringify(json,null,2)+'\n'));
    return files;
}

export function inspectFiles(files,catalog) {
    check(files.has('block.json'),'Package has no block.json.');
    const model = validate(JSON.parse(decoder.decode(files.get('block.json'))),catalog);
    const textures = new Map();
    for (const {id,path} of model.textures) {
        check(files.has(path),'Missing ' + path);
        try { readPng(files.get(path)); }
        catch (error) { throw Error(path + ' — ' + error.message); }
        textures.set(id,files.get(path));
    }
    if (model.preview) {
        check(files.has(model.preview),'Missing ' + model.preview);
        readPng(files.get(model.preview),false);
    }
    return {model,textures};
}

// ZIP32 stored entries. File headers and central directory use the same CRC and name.
export function zip(files) {
    const locals = [], directory = [];
    let offset = 0, centralSize = 0;
    check(files.size<=65535,'Too many ZIP entries.');
    for (const [name,bytes] of files) {
        check(packagePath(name),'Invalid ZIP path.');
        const path = encoder.encode(name), crc = crc32(bytes);
        check(path.length<=65535 && offset+bytes.length+30+path.length<2**32,'ZIP32 size exceeded.');
        const local = new Uint8Array(30+path.length), central = new Uint8Array(46+path.length);
        const l = view(local), c = view(central);
        l.setUint32(0,0x04034b50,true);
        l.setUint16(4,20,true);
        l.setUint16(12,33,true);
        l.setUint32(14,crc,true);
        l.setUint32(18,bytes.length,true);
        l.setUint32(22,bytes.length,true);
        l.setUint16(26,path.length,true);
        local.set(path,30);
        c.setUint32(0,0x02014b50,true);
        c.setUint16(4,20,true);
        central.set(local.subarray(4,30),6);
        c.setUint32(42,offset,true);
        central.set(path,46);
        directory.push(central);
        locals.push(local,bytes);
        offset += local.length+bytes.length;
        centralSize += central.length;
    }
    check(offset+centralSize+22<2**32,'ZIP32 size exceeded.');
    const tail = new Uint8Array(22), t = view(tail);
    t.setUint32(0,0x06054b50,true);
    t.setUint16(8,files.size,true);
    t.setUint16(10,files.size,true);
    t.setUint32(12,centralSize,true);
    t.setUint32(16,offset,true);
    return new Blob([...locals,...directory,tail],{type:'application/zip'});
}

export function unzip(bytes) {
    const data = view(bytes), files = new Map(), names = new Set(), entries = [];
    let offset = 0;
    while (offset+30<=bytes.length && data.getUint32(offset,true)===0x04034b50) {
        const size = data.getUint32(offset+18,true), length = data.getUint16(offset+26,true);
        const start = offset+30+length+data.getUint16(offset+28,true);
        check(!data.getUint16(offset+6,true) && !data.getUint16(offset+8,true) &&
            size===data.getUint32(offset+22,true),
            'Open an editor-created ZIP or extract it and use Open folder.');
        check(start+size<=bytes.length,'Truncated ZIP entry.');
        const name = decoder.decode(bytes.subarray(offset+30,offset+30+length));
        check(packagePath(name) && !names.has(name.toLowerCase()),'Invalid or duplicate ZIP entry.');
        const file = bytes.subarray(start,start+size);
        const crc = data.getUint32(offset+14,true);
        check(crc32(file)===crc,'ZIP checksum failed for '+name);
        files.set(name,file);
        names.add(name.toLowerCase());
        entries.push({name,offset,size,crc});
        offset = start+size;
    }
    const directoryStart = offset;
    for (const entry of entries) {
        check(offset+46<=bytes.length && data.getUint32(offset,true)===0x02014b50,
            'Missing ZIP directory entry.');
        const next = offset+46+data.getUint16(offset+28,true);
        check(next<=bytes.length && !data.getUint16(offset+8,true) && !data.getUint16(offset+10,true) &&
            decoder.decode(bytes.subarray(offset+46,next))===entry.name &&
            data.getUint32(offset+16,true)===entry.crc &&
            data.getUint32(offset+20,true)===entry.size && data.getUint32(offset+24,true)===entry.size &&
            !data.getUint16(offset+34,true) && data.getUint32(offset+42,true)===entry.offset,
            'ZIP directory disagrees with its local file header.');
        offset = next+data.getUint16(offset+30,true)+data.getUint16(offset+32,true);
    }
    check(files.size && offset+22===bytes.length && data.getUint32(offset,true)===0x06054b50 &&
        !data.getUint32(offset+4,true) &&
        data.getUint16(offset+8,true)===files.size && data.getUint16(offset+10,true)===files.size &&
        data.getUint32(offset+12,true)===offset-directoryStart &&
        data.getUint32(offset+16,true)===directoryStart && !data.getUint16(offset+20,true),
        'Invalid ZIP directory footer.');
    return files;
}
