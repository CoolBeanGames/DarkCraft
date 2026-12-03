export const schema = 'darkcraft.mob/1';
export const basis = { units: 'block', up: '+Y', right: '+X', front: '-Z' };
export const faces = ['front', 'top', 'back', 'bottom', 'left', 'right'];
export const roles = ['body', 'head', 'arm', 'leg', 'wing', 'tail', 'decorative'];
export const origin = () => ({ translation: [0, 0, 0], rotation: [0, 0, 0, 1], scale: [1, 1, 1] });
export const add = (a,b) => a.map((x,i) => x+b[i]);
export const sub = (a,b) => a.map((x,i) => x-b[i]);
export const mul = (a,n) => a.map(x => x*n);
const dot = (a,b) => a.reduce((s,x,i) => s+x*b[i],0);
const cross = ([x,y,z],[u,v,w]) => [y*w-z*v,z*u-x*w,x*v-y*u];
export function unit(v) {
  const length = Math.hypot(...v);
  if (!length || !Number.isFinite(length)) throw Error('Expected a finite nonzero vector');
  return mul(v,1/length);
}
export const radians = degrees => degrees*Math.PI/180;
export function axisAngle(axis, angle) {
  return [...mul(unit(axis),Math.sin(angle/2)), Math.cos(angle/2)];
}
export function product(a,b) {
  const [x,y,z] = a, [u,v,w] = b;
  return [a[3]*u+x*b[3]+y*w-z*v, a[3]*v-x*w+y*b[3]+z*u,
    a[3]*w+x*v-y*u+z*b[3], a[3]*b[3]-x*u-y*v-z*w];
}
function rotate(v,q) {
  const t = mul(cross(q,v),2);
  return add(add(v,mul(t,q[3])),cross(q,t));
}
const axes = [[1,0,0],[0,1,0],[0,0,1]];
const linear = (m,v) => m.columns.reduce((a,col,i) => add(a,mul(col,v[i])),[0,0,0]);
export const point = (m,v) => add(m.p,linear(m,v));
function inverseVector(m,v) {
  const [a,b,c] = m.columns;
  const cofactors = [cross(b,c),cross(c,a),cross(a,b)];
  const det = dot(a,cofactors[0]);
  if (!Number.isFinite(det) || Math.abs(det)<1e-15) throw Error('Cannot solve a degenerate joint transform');
  return cofactors.map(cofactor => dot(cofactor,v)/det);
}
export function compose(parent,t) {
  const columns = axes.map((axis,i) => rotate(mul(axis,t.scale[i]),t.rotation));
  return parent ? { p: point(parent,t.translation), columns: columns.map(v => linear(parent,v)) }
    : { p: [...t.translation], columns };
}

export function hierarchy(pack, overrides = new Map()) {
  const parts = new Map(pack.parts.map(p => [p.id,p]));
  const matrices = new Map(), visiting = new Set();
  function visit(id) {
    if (matrices.has(id)) return matrices.get(id);
    if (visiting.has(id)) throw Error('Parent cycle at '+id);
    const part = parts.get(id);
    if (!part) throw Error('Missing part '+id);
    visiting.add(id);
    const matrix = compose(part.parent === null ? null : visit(part.parent),overrides.get(id) ?? part.transform);
    if (![...matrix.p,...matrix.columns.flat()].every(Number.isFinite)) throw Error('Non-finite world transform at '+id);
    visiting.delete(id);
    matrices.set(id,matrix);
    return matrix;
  }
  for (const id of parts.keys()) visit(id);
  return matrices;
}

export const bottomCenter = part => add(part.center,[0,-part.dimensions[1]/2,0]);
export function faceRect(index) { return [index%3*32,Math.floor(index/3)*32,32,32]; }
export function makePart(id,role,parent,texture) {
  return {id,role,parent,transform:origin(),center:[0,0,0],dimensions:[.35,.35,.35],
    faces:Object.fromEntries(faces.map((face,i) => [face,{texture,rect:faceRect(i),rotation:0,flip_u:false,flip_v:false}]))};
}
export function makePack(id,name) {
  return {schema,id,name,basis:{...basis},textures:[{id:'skin',path:'skin.png'}],parts:[],chains:[],
    sockets:[],primary_attack_socket:null,drops:[],drop_equipped:false,
    movement:{type:'hover',height:.5,bob_amplitude:.08,bob_hz:1,wings:[]},
    gait:{cycle_seconds:.8,stance:.6,travel:[0,0,.7],legs:[],swings:[]},attack:null,
    collision:{radius:.4,height:1.5},visual_bounds:{min:[0,0,0],max:[0,0,0]}};
}
export function boxCorners(part) {
  return Array.from({length:8},(_,i) => part.center.map((x,j) => x+(i&(1<<j)?1:-1)*part.dimensions[j]/2));
}
export function bounds(pack, pose = hierarchy(pack)) {
  const all = pack.parts.flatMap(p => boxCorners(p).map(v => point(pose.get(p.id),v)));
  if (!all.length) return {min:[0,0,0],max:[0,0,0]};
  return {
    min:axes.map((_,i) => all.reduce((n,v) => Math.min(n,v[i]),Infinity)),
    max:axes.map((_,i) => all.reduce((n,v) => Math.max(n,v[i]),-Infinity)),
  };
}
const reflect = ([x,y,z]) => [-x,y,z];
export function mirrorPart(source,target,mirrorUV) {
  const [x,y,z,w] = source.transform.rotation;
  target.transform = {translation:reflect(source.transform.translation),rotation:[x,-y,-z,w],scale:[...source.transform.scale]};
  target.center = reflect(source.center);
  target.dimensions = [...source.dimensions];
  if (mirrorUV) {
    target.faces = Object.fromEntries(faces.map(face => {
      const other = {left:'right',right:'left'}[face] ?? face;
      const uv = structuredClone(source.faces[other]);
      const odd = uv.rotation%180 !== 0;
      if (odd) uv.flip_v = !uv.flip_v;
      else uv.flip_u = !uv.flip_u;
      return [face,uv];
    }));
  }
}

export const legChains = pack => pack.chains.filter(c => c.role === 'leg');
export const movementType = (pack,flying) => flying ? 'flying' : pack.parts.some(p => p.role==='leg') ? 'grounded' : 'hover';
export const feet = (pack,pose) => legChains(pack).map(c => ({
  id:c.id, position:point(pose.get(c.parts.at(-1)),c.foot)
}));
export function fitGround(pack) {
  const result = structuredClone(pack);
  if (result.movement.type !== 'grounded') return result;
  const chains = legChains(result);
  if (!chains.length) throw Error('Define a leg chain with a foot marker before fitting ground');
  let pose = hierarchy(result);
  const depth = -Math.min(...feet(result,pose).map(f => f.position[1]));
  const root = result.parts.find(p => p.parent === null);
  root.center[1] += depth;
  for (const part of result.parts.filter(p => p.parent === root.id)) part.transform.translation[1] += depth;
  for (const chain of chains) {
    pose = hierarchy(result);
    const part = result.parts.find(p => p.id === chain.parts[0]);
    const y = point(pose.get(chain.parts.at(-1)),chain.foot)[1];
    const localDelta = inverseVector(pose.get(part.parent),[0,-y,0]);
    part.transform.translation = add(part.transform.translation,localDelta);
  }
  const check = hierarchy(result);
  if (feet(result,check).some(f => Math.abs(f.position[1]) > 1e-6)) throw Error('Feet cannot reach the same rest plane');
  for (const part of result.parts.filter(p => p.symmetry)) {
    const partner = result.parts.find(p => p.id === part.symmetry);
    const expected = structuredClone(partner);
    mirrorPart(part,expected,false);
    if (!sameVector(expected.transform.translation,partner.transform.translation))
      throw Error('Ground fit would break symmetry at '+part.id+'; adjust the foot markers or unlink the pair');
  }
  result.visual_bounds = bounds(result,check);
  return result;
}
const sameVector = (a,b) => a.every((value,i) => Math.abs(value-b[i])<=1e-6);
const mod = (v,p) => ((v%p)+p)%p;
export function evaluate(pack, mode, seconds) {
  const overrides = new Map();
  const parts = new Map(pack.parts.map(p => [p.id,p]));
  const swing = (id,axis,degrees) => {
    const t = overrides.get(id) ?? parts.get(id).transform;
    overrides.set(id,{...t,rotation:product(t.rotation,axisAngle(axis,radians(degrees)))});
  };
  const root = pack.parts.find(p => p.parent===null);
  if ((mode==='hover' || mode==='fly' || mode==='attack' && pack.movement.type!=='grounded') && root) {
    const {height,bob_amplitude,bob_hz,wings} = pack.movement;
    overrides.set(root.id,{...root.transform,translation:[0,height+bob_amplitude*Math.sin(seconds*bob_hz*2*Math.PI),0]});
    if (mode==='fly' || mode==='attack' && pack.movement.type==='flying') {
      for (const wing of wings) swing(wing.part,wing.axis,wing.degrees*Math.sin(seconds*wing.hz*2*Math.PI+radians(wing.phase)));
    }
  }
  if (mode==='attack' && pack.attack) {
    const a = pack.attack, t = mod(seconds,a.seconds)/a.seconds;
    const progress = t<=a.peak ? t/a.peak : (1-t)/(1-a.peak);
    swing(a.joint,a.axis,a.from+(a.to-a.from)*progress);
  }
  const rest = hierarchy(pack);
  if (mode==='walk' && pack.movement.type==='grounded') {
    const cycle = seconds/pack.gait.cycle_seconds;
    for (const g of pack.gait.swings) {
      swing(g.joint,g.axis,g.degrees*Math.cos(2*Math.PI*cycle+radians(g.phase)));
    }
    const chains = new Map(legChains(pack).map(c => [c.id,c]));
    for (const g of pack.gait.legs) {
      const c = chains.get(g.chain);
      if (!c) continue;
      const joint = parts.get(c.parts[0]);
      const phase = mod(cycle+g.phase/360,1);
      const stance = phase < pack.gait.stance;
      const t = stance ? phase/pack.gait.stance : (phase-pack.gait.stance)/(1-pack.gait.stance);
      const foot = point(rest.get(c.parts.at(-1)),c.foot);
      const stride = stance ? 2*t-1 : 1-2*t;
      const base = mul(pack.gait.travel,stride*pack.gait.stance/2);
      const travel = stance ? base : add(base,mul(g.stride_axis,g.stride*Math.sin(2*Math.PI*t)/2));
      const lift = stance ? 0 : g.lift*Math.sin(Math.PI*t);
      swing(g.joint,g.axis,g.degrees*stride);
      const posed = hierarchy(pack,overrides);
      const current = point(posed.get(c.parts.at(-1)),c.foot);
      const target = add(foot,add(travel,[0,lift,0]));
      const t0 = overrides.get(joint.id) ?? joint.transform;
      overrides.set(joint.id,{...t0,translation:add(t0.translation,
        inverseVector(posed.get(joint.parent),sub(target,current)))});
    }
  }
  const partsPose = hierarchy(pack,overrides);
  return {parts:partsPose,sockets:new Map(pack.sockets.map(s => [s.id,compose(partsPose.get(s.parent),s.transform)]))};
}

export function validate(pack,catalog) {
  const check = (ok,path,message) => { if (!ok) throw Error(path+': '+message); };
  const object = (value,path,required,optional=[]) => {
    check(value && typeof value==='object' && !Array.isArray(value),path,'expected object');
    for (const key of required) check(Object.hasOwn(value,key),path+'.'+key,'required');
    for (const key of Object.keys(value)) check(required.includes(key) || optional.includes(key),path+'.'+key,'unknown field in schema 1');
  };
  const list = (a,p) => check(Array.isArray(a),p,'expected array');
  const number = (v,p,min=-Infinity,max=Infinity,integer=false) => check(Number.isFinite(v) &&
    v>=min && v<=max && (!integer || Number.isSafeInteger(v)),p,'number out of range or wrong type');
  const vector = (v,p,n=3,min=-Infinity,max=Infinity) => {
    check(Array.isArray(v) && v.length===n,p,'expected '+n+' numbers');
    v.forEach((x,i) => number(x,p+'['+i+']',min,max));
  };
  const normalized = (v,p,n) => {
    vector(v,p,n);
    check(Math.abs(Math.hypot(...v)-1)<=1e-6,p,'must have unit length');
  };
  const id = (v,p) => check(typeof v==='string' && /^[a-z][a-z0-9_-]{0,63}$/.test(v),p,'invalid stable ID');
  const bool = (v,p) => check(typeof v==='boolean',p,'expected boolean');
  const one = (v,values,p) => check(values.includes(v),p,'expected '+values.join(', '));
  const keyed = (a,p) => {
    list(a,p);
    const map = new Map();
    a.forEach((x,i) => {
      id(x?.id,p+'['+i+'].id');
      check(!map.has(x.id),p,'duplicate ID '+x.id);
      map.set(x.id,x);
    });
    return map;
  };
  const ref = (map,key,p) => {
    check(map.has(key),p,'unresolved ID '+String(key));
    return map.get(key);
  };
  const transform = (t,p) => {
    object(t,p,['translation','rotation','scale']);
    vector(t.translation,p+'.translation');
    normalized(t.rotation,p+'.rotation',4);
    vector(t.scale,p+'.scale',3,Number.MIN_VALUE);
  };
  const catalogIDs = new Set(catalog.map(item => item.id));
  const itemValue = (x,p) => {
    number(x,p,1,Number.MAX_SAFE_INTEGER,true);
    check(catalogIDs.has(x),p,'unresolved catalog item ID '+x);
  };

  check(pack?.schema===schema,'schema','unsupported schema '+String(pack?.schema)+'; expected '+schema);
  object(pack,'pack',['schema','id','name','basis','textures','parts','chains','sockets','primary_attack_socket',
    'drops','drop_equipped','movement','gait','attack','collision','visual_bounds'],['aim','tuning']);
  id(pack.id,'id');
  check(typeof pack.name==='string' && !!pack.name.trim(),'name','expected nonempty name');
  object(pack.basis,'basis',Object.keys(basis));
  for (const key of Object.keys(basis)) one(pack.basis[key],[basis[key]],'basis.'+key);
  const textures = keyed(pack.textures,'textures'), paths = new Set();
  for (const t of textures.values()) {
    const p = 'textures.'+t.id;
    object(t,p,['id','path']);
    check(typeof t.path==='string' && /^(?:[a-z0-9_-]+\/)*[a-z0-9_-]+\.png$/.test(t.path)
      && t.path.split(/[/.]/).every(s => !/^(con|nul|prn|aux|com[0-9]|lpt[0-9])$/.test(s)),p+'.path','expected safe relative lowercase PNG path');
    check(!paths.has(t.path),p,'duplicate texture path');
    paths.add(t.path);
  }
  const parts = keyed(pack.parts,'parts');
  const roots = pack.parts.filter(p => p.parent===null);
  check(roots.length===1 && roots[0].role==='body','parts','one root body required');
  const root = roots[0];
  for (const part of parts.values()) {
    const p = 'parts.'+part.id;
    object(part,p,['id','role','parent','transform','center','dimensions','faces'],['symmetry']);
    one(part.role,roles,p+'.role');
    if (part.parent!==null) ref(parts,part.parent,p+'.parent');
    transform(part.transform,p+'.transform');
    vector(part.center,p+'.center');
    vector(part.dimensions,p+'.dimensions',3,Number.MIN_VALUE);
    object(part.faces,p+'.faces',faces);
    for (const face of faces) {
      const uv = part.faces[face], f = p+'.faces.'+face;
      object(uv,f,['texture','rect','rotation','flip_u','flip_v']);
      ref(textures,uv.texture,f+'.texture');
      vector(uv.rect,f+'.rect',4,0);
      const [x,y,w,h] = uv.rect;
      check(uv.rect.every(Number.isSafeInteger) && w>0 && h>0 && x+w<=96 && y+h<=64,f+'.rect','invalid atlas rectangle');
      one(uv.rotation,[0,90,180,270],f+'.rotation');
      bool(uv.flip_u,f+'.flip_u'); bool(uv.flip_v,f+'.flip_v');
    }
    if (Object.hasOwn(part,'symmetry')) {
      const partner = ref(parts,part.symmetry,p+'.symmetry');
      check(partner!==part && partner.symmetry===part.id && part!==root && partner.role===part.role,p+'.symmetry','expected reciprocal non-root partner of same role');
    }
  }
  const identity = origin();
  for (const key of Object.keys(identity)) check(root.transform[key].every((value,i)=>value===identity[key][i]),
    'parts.'+root.id+'.transform','root transform must be identity');
  const pose = hierarchy(pack);
  for (const part of parts.values()) {
    if (!part.symmetry) continue;
    const partner = parts.get(part.symmetry);
    const parent = parts.get(part.parent);
    check(part.parent===partner.parent || parent.symmetry===partner.parent,'parts.'+part.id+'.symmetry',
      'mirror parents must be shared or paired');
    const expected = structuredClone(partner);
    mirrorPart(part,expected,false);
    const a = expected.transform.rotation, b = partner.transform.rotation;
    check(sameVector(expected.center,partner.center) && sameVector(expected.dimensions,partner.dimensions) &&
      sameVector(expected.transform.translation,partner.transform.translation) &&
      sameVector(expected.transform.scale,partner.transform.scale) && (sameVector(a,b) || sameVector(a,mul(b,-1))),
      'parts.'+part.id+'.symmetry','partner transform does not reflect local X');
  }
  const chains = keyed(pack.chains,'chains'), assigned = new Set();
  for (const chain of chains.values()) {
    const p = 'chains.'+chain.id;
    object(chain,p,['id','role','parts'],['side','region','foot']);
    one(chain.role,['arm','leg'],p+'.role');
    list(chain.parts,p+'.parts');
    check(chain.parts.length>0,p+'.parts','expected at least one link');
    chain.parts.forEach((key,i) => {
      const part = ref(parts,key,p+'.parts');
      check(part.role===chain.role && !assigned.has(key),p+'.parts','wrong role or link already assigned '+key);
      check(i===0 ? parts.get(part.parent)?.role!==chain.role : part.parent===chain.parts[i-1],
        p+'.parts','expected contiguous chain starting at its attachment');
      if (i===0 && chain.role==='leg') {
        let ancestor=parts.get(part.parent);
        while (ancestor) {
          check(ancestor.role!=='leg',p+'.parts','leg chains cannot attach below other leg links');
          ancestor=parts.get(ancestor.parent);
        }
      }
      assigned.add(key);
    });
    if (Object.hasOwn(chain,'side')) one(chain.side,['left','right'],p+'.side');
    if (Object.hasOwn(chain,'region')) one(chain.region,['fore','hind'],p+'.region');
    if (chain.role==='leg') {
      vector(chain.foot,p+'.foot');
      check(!pack.parts.some(part => part.parent===chain.parts.at(-1) && part.role==='leg'),p+'.foot','foot must be on lowest link');
    } else check(!Object.hasOwn(chain,'foot'),p+'.foot','only leg chains have foot markers');
  }
  const sockets = keyed(pack.sockets,'sockets');
  for (const s of sockets.values()) {
    const p = 'sockets.'+s.id;
    object(s,p,['id','parent','transform'],['default_item_id']);
    ref(parts,s.parent,p+'.parent');
    transform(s.transform,p+'.transform');
    if (Object.hasOwn(s,'default_item_id')) itemValue(s.default_item_id,p+'.default_item_id');
  }
  if (pack.primary_attack_socket!==null) ref(sockets,pack.primary_attack_socket,'primary_attack_socket');
  if (pack.attack!==null) {
    const a = pack.attack;
    object(a,'attack',['joint','socket','axis','seconds','peak','from','to']);
    ref(parts,a.joint,'attack.joint');
    const socket = ref(sockets,a.socket,'attack.socket');
    check(a.socket===pack.primary_attack_socket,'attack.socket','must be primary attack socket');
    let ancestor = socket.parent;
    while (ancestor!==null && ancestor!==a.joint) ancestor = parts.get(ancestor).parent;
    check(ancestor!==null && a.joint!==root.id,'attack.joint','must be a non-root socket ancestor');
    normalized(a.axis,'attack.axis',3);
    number(a.seconds,'attack.seconds',Number.MIN_VALUE);
    number(a.peak,'attack.peak',1e-6,1-1e-6);
    number(a.from,'attack.from'); number(a.to,'attack.to');
  }

  list(pack.drops,'drops');
  pack.drops.forEach((d,i) => {
    const p = 'drops['+i+']';
    object(d,p,['item_id','min_quantity','max_quantity','chance']);
    itemValue(d.item_id,p+'.item_id');
    number(d.min_quantity,p+'.min_quantity',0,Number.MAX_SAFE_INTEGER,true);
    number(d.max_quantity,p+'.max_quantity',d.min_quantity,Number.MAX_SAFE_INTEGER,true);
    number(d.chance,p+'.chance',0,1);
  });
  bool(pack.drop_equipped,'drop_equipped');
  const m = pack.movement;
  object(m,'movement',['type','height','bob_amplitude','bob_hz','wings']);
  one(m.type,[movementType(pack,m.type==='flying')],'movement.type');
  for (const key of ['height','bob_amplitude','bob_hz']) number(m[key],'movement.'+key,0);
  list(m.wings,'movement.wings');
  const wings = new Set();
  for (const w of m.wings) {
    object(w,'movement.wings[]',['part','axis','degrees','hz','phase']);
    check(ref(parts,w.part,'wing.part').role==='wing' && !wings.has(w.part),'wing.part','expected unique wing joint');
    wings.add(w.part);
    normalized(w.axis,'wing.axis',3);
    number(w.degrees,'wing.degrees',0); number(w.hz,'wing.hz',0); number(w.phase,'wing.phase',0,360);
  }
  const g = pack.gait;
  object(g,'gait',['cycle_seconds','stance','travel','legs','swings']);
  number(g.cycle_seconds,'gait.cycle_seconds',Number.MIN_VALUE);
  number(g.stance,'gait.stance',1e-6,1-1e-6);
  vector(g.travel,'gait.travel');
  check(g.travel[1]===0,'gait.travel','must be horizontal');
  list(g.swings,'gait.swings');
  const swingJoints=new Set();
  for (const entry of g.swings) {
    object(entry,'gait.swings[]',['joint','phase','axis','degrees']);
    const joint=ref(parts,entry.joint,'gait.swings[].joint');
    check(joint!==root && joint.role!=='leg' && !swingJoints.has(joint.id),'gait.swings[].joint','expected unique non-root, non-leg joint');
    swingJoints.add(joint.id);
    normalized(entry.axis,'gait.swings[].axis',3);
    number(entry.phase,'gait.swings[].phase',0,360);
    number(entry.degrees,'gait.swings[].degrees',0);
  }
  list(g.legs,'gait.legs');
  const walked = new Set();
  for (const leg of g.legs) {
    object(leg,'gait.legs[]',['chain','joint','phase','stride','stride_axis','lift','axis','degrees']);
    const chain = ref(chains,leg.chain,'gait.legs.chain');
    check(chain.role==='leg' && !walked.has(leg.chain) && chain.parts.includes(leg.joint),'gait.legs','expected unique leg chain and joint in that chain');
    walked.add(leg.chain);
    number(leg.phase,'gait.legs.phase',0,360);
    number(leg.stride,'gait.legs.stride',0);
    number(leg.lift,'gait.legs.lift',0); number(leg.degrees,'gait.legs.degrees',0);
    normalized(leg.axis,'gait.legs.axis',3);
    normalized(leg.stride_axis,'gait.legs.stride_axis',3);
    check(Math.abs(leg.stride_axis[1])<1e-8,'gait.legs.stride_axis','must be horizontal');
  }
  if (m.type==='grounded') {
    check(pack.parts.every(p => p.role!=='leg' || assigned.has(p.id)) && walked.size===legChains(pack).length,
      'gait.legs','every grounded leg needs a complete chain and gait assignment');
    for (const f of feet(pack,pose)) check(Math.abs(f.position[1])<=1e-6,'chains.'+f.id+'.foot','rest contact must have Y=0; fit ground');
  }
  object(pack.collision,'collision',['height'],['radius','box']);
  number(pack.collision.height,'collision.height',Number.MIN_VALUE);
  const circle = Object.hasOwn(pack.collision,'radius');
  check(circle !== Object.hasOwn(pack.collision,'box'),'collision','specify either radius or box');
  if (circle) number(pack.collision.radius,'collision.radius',Number.MIN_VALUE);
  else vector(pack.collision.box,'collision.box',2,Number.MIN_VALUE);
  object(pack.visual_bounds,'visual_bounds',['min','max']);
  const expected = bounds(pack,pose);
  for (const key of ['min','max']) {
    vector(pack.visual_bounds[key],'visual_bounds.'+key);
    check(sameVector(pack.visual_bounds[key],expected[key]),'visual_bounds.'+key,'must match rest pose geometry');
  }
  if (Object.hasOwn(pack,'aim')) {
    object(pack.aim,'aim',['part','position']);
    ref(parts,pack.aim.part,'aim.part');
    vector(pack.aim.position,'aim.position');
  }
  if (Object.hasOwn(pack,'tuning')) {
    object(pack.tuning,'tuning',[],['health','speed','attack_reach','attack_damage','temperament','spawn_tags']);
    for (const key of ['health','speed','attack_reach','attack_damage']) {
      if (Object.hasOwn(pack.tuning,key)) number(pack.tuning[key],'tuning.'+key,key==='health'?Number.MIN_VALUE:0);
    }
    if (Object.hasOwn(pack.tuning,'temperament')) id(pack.tuning.temperament,'tuning.temperament');
    if (Object.hasOwn(pack.tuning,'spawn_tags')) {
      list(pack.tuning.spawn_tags,'tuning.spawn_tags');
      for (const tag of pack.tuning.spawn_tags) id(tag,'tuning.spawn_tags');
      check(new Set(pack.tuning.spawn_tags).size===pack.tuning.spawn_tags.length,'tuning.spawn_tags','duplicate tag');
    }
  }
  return pack;
}
