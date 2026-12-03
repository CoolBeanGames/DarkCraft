import { mkdir, writeFile } from 'node:fs/promises';
import { deflateSync } from 'node:zlib';
import { crc32, readCatalog } from './io.mjs';
import { makePack, makePart, fitGround, bounds, bottomCenter, mirrorPart, origin, validate } from './model.mjs';

function chunk(name,bytes) {
  const data = Buffer.concat([Buffer.from(name),bytes]);
  const size = Buffer.alloc(4), crc = Buffer.alloc(4);
  size.writeUInt32BE(bytes.length);
  crc.writeUInt32BE(crc32(data));
  return Buffer.concat([size,data,crc]);
}
function atlas(palette,mark,detail=false) {
  const header = Buffer.alloc(13);
  header.writeUInt32BE(96); header.writeUInt32BE(64,4);
  header[8]=8; header[9]=2;
  const pixels = Buffer.alloc((96*3+1)*64);
  for (let y=0;y<64;y++) for (let x=0;x<96;x++) {
    const u=x%32,v=y%32,panel=Math.floor(x/32)+3*Math.floor(y/32);
    const edge=u<2 || v<2 || u>29 || v>29;
    const seam=v===8+((u+panel*5)%16) || v===24 && u>5 && u<27;
    const diamond = Math.abs(u-16)+Math.abs(v-17)<8;
    const eye = panel===0 && v>=11 && v<=14 && ((u>=6 && u<=12) || (u>=20 && u<=25));
    const glyph = detail && panel===0 && ((u>=8 && u<=11 && v>=16 && v<=25) ||
      (u>=8 && u<=20 && v>=16 && v<=18) || (u>=8 && u<=16 && v>=21 && v<=23));
    const index = y*289+1+x*3;
    const tone = ((x*19+y*11+x*y*7)%15)-7;
    const color = eye || glyph ? mark : palette.map(c => Math.max(0,Math.min(255,
      c+tone+(edge?-28:seam?25:diamond?12:0)-panel*3)));
    pixels.set(color,index);
  }
  return Buffer.concat([Buffer.from([137,80,78,71,13,10,26,10]),chunk('IHDR',header),
    chunk('IDAT',deflateSync(pixels)),chunk('IEND',Buffer.alloc(0))]);
}

function box(pack,id,role,parent,p,size,center=[0,0,0]) {
  const part = makePart(id,role,parent,'skin');
  part.transform.translation=p; part.dimensions=size; part.center=center;
  if (role!=='head' && role!=='body') part.faces.front.rect=[64,0,32,32];
  pack.parts.push(part);
  return part;
}
function pair(pack,left,id) {
  const right = makePart(id,left.role,left.parent,'skin');
  left.symmetry=right.id; right.symmetry=left.id;
  mirrorPart(left,right,false);
  pack.parts.push(right);
  return right;
}
function leg(pack,part,side,phase,region,terminal=part) {
  const chain = {id:part.id,role:'leg',parts:terminal===part?[part.id]:[part.id,terminal.id],side,foot:bottomCenter(terminal)};
  if (region) chain.region=region;
  pack.chains.push(chain);
  pack.gait.legs.push({chain:part.id,joint:part.id,phase,stride:.42,stride_axis:[0,0,1],lift:.16,axis:[1,0,0],degrees:19});
}
const biped = makePack('cinder-sentinel','Cinder Sentinel');
biped.textures.push({id:'insignia',path:'insignia.png'});
box(biped,'body','body',null,[0,0,0],[.75,.8,.44],[0,1.12,0]);
box(biped,'head','head','body',[0,1.62,-.04],[.56,.48,.49],[0,.08,0]).faces.front.texture='insignia';
const thigh = box(biped,'leg-l','leg','body',[-.22,.75,0],[.29,.4,.32],[0,-.18,0]);
const thighR = pair(biped,thigh,'leg-r');
const shin = box(biped,'shin-l','leg','leg-l',[0,-.38,0],[.25,.37,.37],[0,-.19,-.03]);
const shinR = pair(biped,shin,'shin-r');
shinR.parent=thighR.id;
leg(biped,thigh,'left',0,undefined,shin);
leg(biped,thighR,'right',180,undefined,shinR);
const arm = box(biped,'arm-l','arm','body',[-.53,1.4,0],[.28,.59,.29],[0,-.24,0]);
const armR = pair(biped,arm,'arm-r');
arm.faces.front={texture:'insignia',rect:[3,0,24,32],rotation:90,flip_u:true,flip_v:false};
armR.faces.front.flip_v=true;
const glove=box(biped,'glove','arm','arm-r',[0,-.52,-.08],[.26,.25,.24],[0,-.06,0]);
biped.chains.push({id:'sword-arm',role:'arm',side:'right',parts:[armR.id,glove.id]});
biped.gait.swings.push({joint:'arm-r',axis:[1,0,0],phase:0,degrees:14},
  {joint:'arm-l',axis:[1,0,0],phase:180,degrees:14});
biped.sockets.push({id:'grip',parent:glove.id,transform:{...origin(),translation:[0,-.1,-.17]},default_item_id:152},
  {id:'offhand',parent:arm.id,transform:{...origin(),translation:[0,-.48,-.12]}});
biped.primary_attack_socket='grip';
biped.attack={joint:'arm-r',socket:'grip',axis:[1,0,0],seconds:.9,peak:.48,from:-28,to:104};
biped.drops.push({item_id:180,min_quantity:1,max_quantity:3,chance:.65});
biped.movement.type='grounded';
biped.aim={part:'head',position:[0,.11,-.25]};

const quadruped = makePack('mossback','Mossback');
box(quadruped,'body','body',null,[0,0,0],[.85,.52,1.42],[0,.82,0]);
box(quadruped,'head','head','body',[0,.91,-.77],[.51,.42,.49],[0,.08,-.11]);
box(quadruped,'shell','decorative','body',[0,1.2,.05],[.72,.3,.89]);
for (const [region,z,length] of [['fore',-.48,.64],['hind',.49,.43]]) {
  const left = box(quadruped,region+'-l','leg','body',[-.35,.65,z],[.24,length,.34],[0,-length/2,0]);
  const right = pair(quadruped,left,region+'-r');
  leg(quadruped,left,'left',region==='fore'?0:180,region);
  leg(quadruped,right,'right',region==='fore'?180:0,region);
}
quadruped.movement.type='grounded';
quadruped.collision={box:[.72,1.2],height:1.2};

const hover = makePack('lantern-wick','Lantern Wick');
box(hover,'body','body',null,[0,0,0],[.58,.73,.54],[0,.41,0]);
box(hover,'crown','head','body',[0,.83,0],[.41,.22,.41]);
box(hover,'wick','tail','body',[0,.14,.14],[.21,.28,.22],[0,-.13,0]);
hover.movement.height=.63;
hover.movement.bob_amplitude=.14;
hover.collision={radius:.30,height:1};

const flyer = makePack('dusk-kite','Dusk Kite');
box(flyer,'body','body',null,[0,0,0],[.44,.35,.72],[0,.43,0]);
box(flyer,'head','head','body',[0,.46,-.39],[.34,.34,.34]);
const wing = box(flyer,'wing-l','wing','body',[-.19,.48,0],[.81,.12,.46],[-.39,0,.06]);
const wingR = pair(flyer,wing,'wing-r');
box(flyer,'tail','tail','body',[0,.42,.48],[.24,.1,.46]);
flyer.movement.type='flying';
flyer.movement.height=.88;
flyer.collision={radius:.29,height:.68};
flyer.movement.wings=[{part:wing.id,axis:[0,0,1],degrees:32,hz:2,phase:0},
  {part:wingR.id,axis:[0,0,-1],degrees:32,hz:2,phase:0}];

const items=await readCatalog();
for (const [source,color,accent] of [
  [biped,[141,64,45],[255,207,114]], [quadruped,[78,120,83],[211,236,156]],
  [hover,[120,76,144],[252,189,113]], [flyer,[65,98,145],[142,232,253]]
]) {
  const pack=fitGround(source);
  pack.visual_bounds=bounds(pack);
  validate(pack,items);
  const dir = new URL('samples/'+pack.id+'/',import.meta.url);
  await mkdir(dir,{recursive:true});
  await writeFile(new URL('mob.json',dir),JSON.stringify(pack,null,2)+'\n');
  await writeFile(new URL('skin.png',dir),atlas(color,accent));
  if (pack.id===biped.id) await writeFile(new URL('insignia.png',dir),atlas([164,83,54],accent,true));
}
