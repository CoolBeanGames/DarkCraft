import assert from 'node:assert/strict';
import { readFile, mkdtemp, mkdir, writeFile, rm } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { performance } from 'node:perf_hooks';
import test from 'node:test';
import { axisAngle, bounds, bottomCenter, compose, evaluate, feet, fitGround, hierarchy, legChains, makePack,
  makePart, mirrorPart, origin, point, radians, validate } from './model.mjs';
import { checkPNG, loadPack, readCatalog } from './io.mjs';

const items=await readCatalog();
const idList=['cinder-sentinel','mossback','lantern-wick','dusk-kite'];
const dirs=idList.map(id=>fileURLToPath(new URL('samples/'+id,import.meta.url)));
const [biped,quad,hover,flyer]=await Promise.all(dirs.map(dir=>loadPack(dir,items)));
const close=(a,b)=>assert.ok(Math.abs(a-b)<1e-6,a+' vs '+b);
const near=(a,b)=>a.forEach((v,i)=>close(v,b[i]));

test('all four complete packs round-trip with exact manifest values and texture bytes',async()=>{
  const root=await mkdtemp(join(tmpdir(),'darkcraft-mobs-'));
  try {
    for (const [index,original] of [biped,quad,hover,flyer].entries()) {
      const destination=join(root,original.id);
      await mkdir(destination);
      await writeFile(join(destination,'mob.json'),JSON.stringify(original,null,2));
      for (const texture of original.textures) {
        const source=await readFile(join(dirs[index],texture.path));
        await writeFile(join(destination,texture.path),source);
        assert.deepEqual(await readFile(join(destination,texture.path)),source);
      }
      assert.deepEqual(await loadPack(destination,items),original);
    }
  } finally {
    await rm(root,{recursive:true,force:true});
  }
});

test('right-handed rotation, pivot, scale and nested parent composition',()=>{
  const q=axisAngle([0,1,0],radians(90));
  const parent=compose(null,{translation:[1,2,3],rotation:q,scale:[2,3,4]});
  near(point(parent,[1,1,0]),[1,5,1]);
  const child=compose(parent,{...origin(),translation:[0,1,0]});
  near(point(child,[0,0,-1]),[-3,5,3]);
});

test('symmetry preserves distinct IDs and reflects the cuboid, with optional UV reflection',()=>{
  const source=structuredClone(biped.parts.find(p=>p.id==='arm-l'));
  const target=structuredClone(biped.parts.find(p=>p.id==='arm-r'));
  const oldFaces=structuredClone(target.faces);
  source.transform.rotation=axisAngle([0,1,0],.48);
  source.transform.scale=[1.2,.4,2];
  source.center=[.13,-.2,.08];
  mirrorPart(source,target,false);
  assert.equal(target.id,'arm-r');
  assert.deepEqual(target.faces,oldFaces);
  const a=point(compose(null,source.transform),[.2,.4,.7]);
  const b=point(compose(null,target.transform),[-.2,.4,.7]);
  near(b,[-a[0],a[1],a[2]]);
  mirrorPart(source,target,true);
  assert.equal(target.faces.front.texture,'insignia');
  assert.equal(target.faces.front.rotation,90);
  assert.equal(target.faces.front.flip_u,true);
  assert.equal(target.faces.front.flip_v,true);
  assert.deepEqual(target.faces.right.rect,source.faces.left.rect);
});

test('ground fit preserves unequal leg lengths, applies scale and rotation and validates feet',()=>{
  assert.notEqual(quad.parts.find(p=>p.id==='fore-l').dimensions[1],quad.parts.find(p=>p.id==='hind-l').dimensions[1]);
  assert.notEqual(quad.parts.find(p=>p.id==='fore-l').transform.translation[1],
    quad.parts.find(p=>p.id==='hind-l').transform.translation[1]);
  const draft=structuredClone(quad);
  const left=draft.parts.find(p=>p.id==='fore-l'), right=draft.parts.find(p=>p.id==='fore-r');
  left.transform.rotation=axisAngle([1,0,0],.18);
  left.transform.scale=[.9,1.13,1];
  left.dimensions[1]=.75;
  mirrorPart(left,right,false);
  for (const chain of legChains(draft).slice(0,2)) chain.foot=bottomCenter(draft.parts.find(p=>p.id===chain.parts[0]));
  const fitted=fitGround(draft);
  for (const f of feet(fitted,hierarchy(fitted))) close(f.position[1],0);
  assert.deepEqual(fitted.parts.map(p=>p.dimensions),draft.parts.map(p=>p.dimensions));
  assert.notEqual(fitted.parts[0].center[1],draft.parts[0].center[1]);
  validate(fitted,items);
  validate(fitGround(fitted),items);
  draft.chains[0].foot[1]-=.2;
  assert.throws(()=>fitGround(draft),/break symmetry/);
});

test('biped opposition and diagonal trot keep individual stance feet stationary in world space',()=>{
  assert.deepEqual(biped.gait.legs.map(g=>g.phase),[0,180]);
  assert.deepEqual(quad.gait.legs.map(g=>g.phase),[0,180,180,0]);
  for (const pack of [biped,quad]) {
    for (const f of feet(pack,hierarchy(pack))) close(f.position[1],0);
    let previous=new Map(), swingCount=0, stanceCount=0;
    for (let i=0;i<=320;i++) {
      const cycle=i/160;
      const pose=evaluate(pack,'walk',cycle*pack.gait.cycle_seconds);
      for (const f of feet(pack,pose.parts)) {
        const leg=pack.gait.legs.find(g=>g.chain===f.id);
        const phase=(cycle+leg.phase/360)%1;
        if (phase<pack.gait.stance-1e-7 && phase>1e-7) {
          const world=f.position.map((v,j)=>v-pack.gait.travel[j]*cycle);
          close(world[1],0);
          if (previous.has(f.id)) near(world,previous.get(f.id));
          previous.set(f.id,world); stanceCount++;
        } else {
          previous.delete(f.id);
          if (phase>pack.gait.stance+1e-7) {assert.ok(f.position[1]>0); swingCount++;}
        }
      }
    }
    assert.ok(swingCount>0 && stanceCount>0);
  }
});

test('equipment follows socket parent in walk and attack, optional weaponless socket remains',()=>{
  const socket=biped.sockets.find(s=>s.id==='grip');
  const offhand=biped.sockets.find(s=>s.id==='offhand');
  assert.equal(socket.default_item_id,152);
  assert.ok(!Object.hasOwn(offhand,'default_item_id'));
  const rest=evaluate(biped,'idle',0);
  const walk=evaluate(biped,'walk',0);
  const attack=evaluate(biped,'attack',biped.attack.seconds*biped.attack.peak);
  for (const pose of [walk,attack]) {
    assert.notDeepEqual(pose.sockets.get('grip'),rest.sockets.get('grip'));
    assert.deepEqual(pose.sockets.get('grip'),compose(pose.parts.get(socket.parent),socket.transform));
  }
  assert.deepEqual(attack.sockets.get('offhand'),rest.sockets.get('offhand'));
});

test('legless hover and flying bob and flap; flying can also use legs',()=>{
  assert.equal(hover.movement.type,'hover');
  const h0=evaluate(hover,'hover',0);
  const h1=evaluate(hover,'hover',.25/hover.movement.bob_hz);
  close(h0.parts.get('body').p[1],hover.movement.height);
  close(h1.parts.get('body').p[1],hover.movement.height+hover.movement.bob_amplitude);
  const f0=evaluate(flyer,'fly',0);
  const f1=evaluate(flyer,'fly',.125);
  assert.notDeepEqual(f0.parts.get('wing-l').columns,f1.parts.get('wing-l').columns);
  const air=structuredClone(biped);
  air.movement.type='flying';
  validate(air,items);
  assert.ok(evaluate(air,'fly',0).parts.get('body').p[1]>0);
});

test('strict validation rejects malformed data and unresolved IDs with the offending field',()=>{
  const cases=[
    [m=>m.schema='darkcraft.mob/2',/schema.*darkcraft.mob\/2/],
    [m=>m.parts.push(m.parts[0]),/duplicate ID body/],
    [m=>m.textures.push(m.textures[0]),/duplicate ID skin/],
    [m=>m.sockets.push(m.sockets[0]),/duplicate ID grip/],
    [m=>m.parts[2].parent='missing',/unresolved ID missing/],
    [m=>m.parts.find(p=>p.id==='arm-r').parent='glove',/cycle/],
    [m=>m.parts[2].transform.translation[1]=Infinity,/translation/],
    [m=>m.parts[2].transform.rotation=[0,0,0,2],/unit length/],
    [m=>m.parts[2].transform.scale[0]=0,/scale/],
    [m=>m.parts[2].dimensions[2]=-1,/dimensions/],
    [m=>m.parts[0].faces.front.rect=[96,0,32,32],/invalid atlas rectangle/],
    [m=>m.parts[0].faces.front.rotation=45,/rotation/],
    [m=>m.parts[0].faces.front.texture='missing',/unresolved ID missing/],
    [m=>m.textures[0].path='../outside.png',/safe relative/],
    [m=>m.textures[0].path='C:/skin.png',/safe relative/],
    [m=>m.sockets[0].default_item_id=800000,/default_item_id.*800000/],
    [m=>m.drops[0].item_id=800000,/item_id.*800000/],
    [m=>m.drops[0].chance=1.01,/chance/],
    [m=>m.drops[0].min_quantity=-1,/min_quantity/],
    [m=>m.drops[0].max_quantity=0,/max_quantity/],
    [m=>m.collision.radius=0,/radius/],
    [m=>m.attack.joint='head',/socket ancestor/],
    [m=>m.primary_attack_socket='bad',/unresolved ID bad/],
    [m=>m.gait.legs.pop(),/gait assignment/],
    [m=>m.gait.travel[1]=1,/horizontal/],
    [m=>m.chains[0].foot[1]+=.1,/Y=0/],
    [m=>m.parts[0].newField=true,/unknown field/]
  ];
  for (const [mutate,predicate] of cases) {
    const bad=structuredClone(biped); mutate(bad);
    assert.throws(()=>validate(bad,items),predicate);
  }
  assert.equal(hover.drops.length,0);
});

test('PNG validation rejects corrupted and wrong-size textures',async()=>{
  const bytes=await readFile(join(dirs[0],'skin.png'));
  checkPNG(bytes);
  const bad=Buffer.from(bytes); bad[40]^=1;
  assert.throws(()=>checkPNG(bad),/checksum/);
  assert.throws(()=>checkPNG(bytes.subarray(0,50)),/truncated/);
  const block=await readFile(new URL('../../assets/catalog/textures/block-1.png',import.meta.url));
  checkPNG(block);
});

test('new one-piece leg can fit to Y=0 without changing the body dimensions',()=>{
  const pack=makePack('test-mob','Test Mob');
  const body=makePart('body','body',null,'skin'), leg=makePart('leg','leg','body','skin');
  pack.parts.push(body,leg);
  pack.movement.type='grounded';
  pack.chains.push({id:'leg',role:'leg',parts:['leg'],foot:bottomCenter(leg)});
  pack.gait.legs.push({chain:'leg',joint:'leg',phase:0,stride:.2,stride_axis:[0,0,1],lift:.1,axis:[1,0,0],degrees:20});
  pack.visual_bounds=bounds(pack);
  const fitted=fitGround(pack);
  assert.deepEqual(body.dimensions,fitted.parts[0].dimensions);
  validate(fitted,items);
});

if (process.argv.includes('--benchmark')) {
  test('pose evaluation benchmark',t=>{
    const poses=2400, samples=[];
    for (let i=0;i<poses;i++) {
      const pack=i%2?quad:biped;
      const start=performance.now();
      evaluate(pack,'walk',i/60);
      if (i>=400) samples.push(performance.now()-start);
    }
    samples.sort((a,b)=>a-b);
    const percentile=p=>samples[Math.ceil(samples.length*p)-1].toFixed(3);
    t.diagnostic(samples.length+' sampled frames, p50/p95/p99 '+
      [percentile(.5),percentile(.95),percentile(.99)].join(' / ')+' ms');
  });
}
