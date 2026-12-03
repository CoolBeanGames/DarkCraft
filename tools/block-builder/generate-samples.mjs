import {deflateSync} from 'node:zlib';
import {mkdir,writeFile} from 'node:fs/promises';
import {fileURLToPath} from 'node:url';
import {dirname} from 'node:path';
import {createModel,createPart,settle,quaternion,portId,sides} from './model.mjs';
import {crc32,packFiles} from './package.mjs';

function chunk(name,data) {
    const head = Buffer.alloc(8), tail = Buffer.alloc(4);
    head.writeUInt32BE(data.length);
    head.write(name,4);
    tail.writeUInt32BE(crc32(Buffer.concat([head.subarray(4),data])));
    return Buffer.concat([head,data,tail]);
}

function atlas(palette) {
    const header = Buffer.alloc(13);
    header.writeUInt32BE(96,0);
    header.writeUInt32BE(64,4);
    header[8] = 8;
    header[9] = 2;
    const pixels = Buffer.alloc(64*289);
    for (let y=0;y<64;y++) for (let x=0;x<96;x++) {
        const panel = (y>>5)*3+(x>>5);
        const a = x%32, b = y%32;
        const edge = a<2 || b<2 || a>29 || b>29;
        const arrow = (a>=8 && a<=11 && b>=6 && b<23) || (b>=6 && b<=10 && a>=8 && a<21);
        const rivet = a>=24 && a<=26 && b>=23 && b<=25;
        const light = edge ? .5 : ((a>>2)+(b>>2))%2 ? .83 : 1;
        const color = arrow ? [238,225,183] : rivet ? [41,39,44] : palette[panel].map(c => Math.round(c*light));
        pixels.set(color,y*289+1+x*3);
    }
    return Buffer.concat([Buffer.from([137,80,78,71,13,10,26,10]),chunk('IHDR',header),
        chunk('IDAT',deflateSync(pixels)),chunk('IEND',Buffer.alloc(0))]);
}

const colors = [
    [[163,89,135],[66,155,142],[64,106,180],[181,118,65],[118,149,83],[159,93,77]],
    [[129,82,54],[184,137,86],[118,76,51],[94,66,47],[165,112,67],[133,91,58]],
    [[69,105,122],[68,158,121],[148,86,54],[140,122,79],[79,113,129],[89,122,136]]
];

function make(key,name) {
    const model = createModel(key,name,[1,1,1]);
    model.textures.push({id:'atlas',path:'textures/atlas.png'});
    return model;
}

const cube = make('six-face-cube','Six-face cube');
cube.parts.push(createPart('cube','Cube',[1,1,1],'atlas'));
Object.assign(cube.parts[0].faces[0].material,{rect:[2,3,24,22],rotation:90,flipU:true});

const shelf = make('rotated-shelf','Rotated shelf');
const base = createPart('base','Foot',[.64,.14,.56],'atlas');
const upright = createPart('upright','Upright',[.16,.42,.16],'atlas');
upright.translation[1] = .35;
const deck = createPart('deck','Raised shelf',[.54,.10,.42],'atlas');
deck.translation[1] = .61;
deck.orientation = quaternion([0,22,0]);
deck.faces[0].tags = ['trim:edge','Decorative / 手作り'];
shelf.parts.push(base,upright,deck);

const machine = make('port-machine','Port machine');
const housing = createPart('housing','Housing',[1,1,1],'atlas');
for (const [side,name] of [['top','input'],['back','fuel'],['bottom','output']]) {
    const face = housing.faces.find(f => f.side === side);
    face.tags = ['port:'+name,'connect:pipe'];
    face.port = {id:portId(face),name};
}
machine.parts.push(housing);

for (const [i,model] of [cube,shelf,machine].entries()) {
    const files = packFiles(settle(model),new Map([['atlas',atlas(colors[i])]]));
    for (const [name,bytes] of files) {
        const path = fileURLToPath(new URL('samples/'+model.key+'/'+name,import.meta.url));
        await mkdir(dirname(path),{recursive:true});
        await writeFile(path,bytes);
    }
}
