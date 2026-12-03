import { makePack, makePart, origin, validate, bounds, hierarchy, fitGround, bottomCenter, mirrorPart,
  roles, faces, faceRect, movementType, legChains, axisAngle, radians, product, unit } from './model.mjs';
import { render } from './preview.mjs';

const $ = id => document.getElementById(id);
const presets = ['idle','walk','hover','fly','attack'];
const catalog = new Map(), icons = new Map();
let pack, files = new Map(), images = new Map(), selected, tab='part', face='front';
let mirrorUV=false, time=0, paused=false, revision=0, saved=0, loading=false;
const state = {yaw:-.56,pitch:.32,zoom:1,mode:'idle',selected:null,showCollision:true,showJoints:true,showEquipment:true};

function el(tag, props={}, children=[]) {
  const node=document.createElement(tag);
  Object.assign(node,props);
  node.append(...children);
  return node;
}
function label(text,control) { return el('label',{},[text,control]); }
function button(text,callback,disabled=false) {
  return el('button',{textContent:text,disabled,onclick:() => act(callback)});
}
function select(values,current,update) {
  const control=el('select',{},values.map(e => {
    const [value,text]=Array.isArray(e)?e:[e,e];
    return el('option',{value,textContent:text});
  }));
  control.value=current;
  control.onchange=() => act(() => update(control.value));
  return control;
}
function field(value,update,type='text',disabled=false) {
  const control=el('input',{value,type,disabled});
  if (type==='number') control.step='any';
  control.onchange=() => act(() => {
    const input=type==='number'?control.valueAsNumber:control.value;
    if (type==='number' && !Number.isFinite(input)) throw Error('Enter a finite number');
    update(input);
  });
  return control;
}
function checkBox(text,value,update) {
  const input=el('input',{type:'checkbox',checked:value,onchange:() => act(() => update(input.checked))});
  return el('label',{className:'check'},[input,text]);
}
function vector(text,values,update,names=['X','Y','Z','W']) {
  const entries=values.map((value,i) => {
    const input=field(value,(n) => update(values.map((v,j) => i===j?n:v)),'number');
    input.title=names[i]; input.setAttribute('aria-label',text+' '+names[i]);
    return input;
  });
  const group=el('div',{className:'triplet'},entries);
  group.style.setProperty('--n',values.length);
  return el('div',{className:'group'},[el('strong',{textContent:text}),group]);
}
function group(title,children) { return el('div',{className:'group'},[el('strong',{textContent:title}),...children]); }
function groupBar(...children) { return el('div',{className:'bar compact'},children); }
function note(text) { return el('p',{className:'note',textContent:text}); }
function status(message,error=false) {
  $('status').textContent=message;
  $('status').classList.toggle('error',error);
}
async function act(fn) {
  try { await fn(); }
  catch (error) { if (error.name!=='AbortError') status(error.message,true); }
}
function part() { return pack.parts.find(p => p.id===selected); }
function idFor(list,suffix) {
  const ids=new Set(list.map(p=>p.id));
  if (!ids.has(suffix)) return suffix;
  for (let n=2;;n++) if (!ids.has(suffix+'-'+n)) return suffix+'-'+n;
}
function defaultMode() { return {grounded:'idle',hover:'hover',flying:'fly'}[pack.movement.type]; }
function redraw() {
  if (!pack) return;
  $('name').value=pack.name; $('mob-id').value=pack.id;
  $('stage-name').textContent=pack.name;
  $('move-label').textContent=pack.movement.type;
  $('flying').checked=pack.movement.type==='flying';
  $('fit').disabled=pack.movement.type!=='grounded';
  const tree=[];
  const walk=(parent,depth) => {
    for (const p of pack.parts.filter(p=>p.parent===parent)) {
      const row=button(p.id,() => {selected=p.id; redraw();});
      row.append(el('small',{textContent:' '+p.role}));
      row.style.paddingLeft=(8+depth*11)+'px';
      row.setAttribute('aria-pressed',p.id===selected);
      tree.push(row);
      walk(p.id,depth+1);
    }
  };
  walk(null,0);
  $('tree').replaceChildren(...tree);
  $('textures').replaceChildren(...pack.textures.map(t => el('div',{className:'texture-row'},[
    el('span',{textContent:t.id,title:t.path}),thumb(images.get(t.id)?.src??'',true),
    button('Remove',() => {
      change(draft => {
        if (draft.parts.some(p => faces.some(f => p.faces[f].texture===t.id))) throw Error('Reassign faces using '+t.id+' before removing it');
        draft.textures=draft.textures.filter(entry=>entry.id!==t.id);
      });
      files.delete(t.id);
      const image=images.get(t.id);
      if (image) URL.revokeObjectURL(image.src);
      images.delete(t.id); redraw();
    })
  ])));
  $('modes').replaceChildren(...presets.map(mode => {
    const unavailable=(mode==='walk' && pack.movement.type!=='grounded') || (mode==='attack' && !pack.attack);
    const b=button(mode[0].toUpperCase()+mode.slice(1),() => {state.mode=mode; time=0; redraw();},unavailable);
    b.setAttribute('aria-pressed',mode===state.mode);
    return b;
  }));
  document.querySelectorAll('#tabs button').forEach(b => b.setAttribute('aria-pressed',b.dataset.tab===tab));
  state.selected=selected;
  $('panel').replaceChildren(...({part:partPanel,faces:facesPanel,sockets:socketsPanel,drops:dropsPanel,rig:rigPanel}[tab]()));
}
function change(update,{ground=false,structure=false}={}) {
  let draft=structuredClone(pack);
  update(draft);
  if (structure) rebuildLegs(draft);
  draft.visual_bounds=bounds(draft);
  let diagnostic;
  if (ground) {
    try { draft=fitGround(draft); }
    catch (error) { diagnostic=error.message; }
  }
  try { validate(draft,[...catalog.values()]); }
  catch (error) { diagnostic ??=error.message; }
  const changedMovement=draft.movement.type!==pack.movement.type;
  pack=draft;
  revision++;
  if (changedMovement || state.mode==='attack' && !pack.attack) {state.mode=defaultMode(); time=0;}
  redraw();
  status(diagnostic ?? 'Unsaved changes',Boolean(diagnostic));
}
function rebuildLegs(draft) {
  draft.movement.type=movementType(draft,draft.movement.type==='flying');
  const legs=draft.parts.filter(p=>p.role==='leg');
  const old=legChains(draft);
  draft.chains=draft.chains.filter(c=>c.role!=='leg');
  const assignments=[];
  for (const start of legs.filter(p=>!legs.some(other=>other.id===p.parent))) {
    const links=[start];
    let children=legs.filter(p=>p.parent===links.at(-1).id);
    while (children.length===1) {
      links.push(children[0]);
      children=legs.filter(p=>p.parent===links.at(-1).id);
    }
    const previous=old.find(c=>c.parts[0]===start.id);
    const terminal=links.at(-1);
    const chain={id:previous?.id??idFor(draft.chains,start.id),role:'leg',parts:links.map(p=>p.id),
      foot:previous?.parts.at(-1)===terminal.id?previous.foot:bottomCenter(terminal)};
    if (previous?.side) chain.side=previous.side;
    if (previous?.region) chain.region=previous.region;
    draft.chains.push(chain);
    const gait=draft.gait.legs.find(g=>g.chain===chain.id && chain.parts.includes(g.joint));
    assignments.push(gait??{chain:chain.id,joint:start.id,phase:0,stride:.42,stride_axis:[0,0,1],lift:.15,axis:[1,0,0],degrees:18});
  }
  const ids=new Set(draft.gait.legs.map(g=>g.chain));
  if (assignments.length===2 && assignments.some(g=>!ids.has(g.chain))) {
    assignments[0].phase=0; assignments[1].phase=180;
  }
  draft.gait.legs=assignments;
}
function editPart(update,{ground=true,mirror=true,structure=false}={}) {
  change(draft => {
    const p=draft.parts.find(p=>p.id===selected);
    const oldBottom=bottomCenter(p);
    update(p,draft);
    const partner=draft.parts.find(other=>other.id===p.symmetry);
    function followBottom(target,previous) {
      const c=legChains(draft).find(chain=>chain.parts.at(-1)===target.id);
      if (c?.foot.every((n,i)=>n===previous[i])) c.foot=bottomCenter(target);
    }
    followBottom(p,oldBottom);
    if (partner && mirror) {
      const oldPartnerBottom=bottomCenter(partner);
      mirrorPart(p,partner,mirrorUV);
      followBottom(partner,oldPartnerBottom);
    }
  },{ground,structure});
}
function partPanel() {
  const p=part();
  if (!p) return [note('Add a body to start building.')];
  const controls=[el('h2',{textContent:p.id})];
  if (p.parent!==null) {
    const descendants=new Set([p.id]);
    let count;
    do {
      count=descendants.size;
      for (const child of pack.parts) if (descendants.has(child.parent)) descendants.add(child.id);
    } while (descendants.size!==count);
    const parents=pack.parts.filter(other=>!descendants.has(other.id) && other.id!==p.symmetry).map(other=>other.id);
    controls.push(label('Parent',select(parents,p.parent,parent => editPart((target,draft) => {
      target.parent=parent;
      const partner=draft.parts.find(other=>other.id===target.symmetry);
      if (partner) partner.parent=draft.parts.find(other=>other.id===parent).symmetry??parent;
      hierarchy(draft);
    },{structure:true}))));
    controls.push(vector('Joint position',p.transform.translation,v=>editPart(part=>part.transform.translation=v)));
    controls.push(vector('Joint rotation quaternion',p.transform.rotation,v=>editPart(part=>part.transform.rotation=unit(v))));
    const rotate=el('select',{},['X','Y','Z'].map((a,i)=>el('option',{value:i,textContent:a})));
    rotate.setAttribute('aria-label','Rotate axis');
    const degrees=el('input',{type:'number',value:15,step:'any',title:'Degrees'});
    degrees.setAttribute('aria-label','Rotate degrees');
    controls.push(group('Rotate around local axis',[
      el('div',{className:'triplet'},[rotate,degrees,button('Apply',() => {
        if (!Number.isFinite(degrees.valueAsNumber)) throw Error('Enter a finite angle');
        const axis=[0,0,0]; axis[Number(rotate.value)]=1;
        editPart(part=>part.transform.rotation=unit(product(part.transform.rotation,axisAngle(axis,radians(degrees.valueAsNumber)))));
      })])
    ]));
    controls.push(vector('Joint scale',p.transform.scale,v=>editPart(part=>part.transform.scale=positive(v))));
  } else controls.push(note('Root joint is fixed at the ground origin. Move its box center to position the body.'));
  controls.push(vector('Box center from pivot',p.center,v=>editPart(part=>part.center=v)),
    vector('Box dimensions',p.dimensions,v=>editPart(part=>part.dimensions=positive(v))));
  const chain=legChains(pack).find(c=>c.parts.at(-1)===p.id);
  if (chain) {
    const setFoot=foot=>editPart((target,draft) => {
      draft.chains.find(c=>c.id===chain.id).foot=foot;
      const other=legChains(draft).find(c=>c.parts.at(-1)===target.symmetry);
      if (other) other.foot=[-foot[0],foot[1],foot[2]];
    },{mirror:false});
    controls.push(vector('Foot marker',chain.foot,setFoot),button('Use box bottom center',()=>setFoot(bottomCenter(p))));
  }
  if (p.parent!==null) controls.push(group('Symmetry',[
    note(p.symmetry?'Linked to '+p.symmetry:'Reflects across the parent-local X midline.'),
    checkBox('Mirror UV assignments',mirrorUV,value=>{mirrorUV=value; if (value && p.symmetry) editPart(()=>{},{ground:false});}),
    p.symmetry?button('Unlink pair',()=>editPart((target,draft)=>{
      delete draft.parts.find(other=>other.id===target.symmetry).symmetry;
      delete target.symmetry;
    },{ground:false})):button('Create mirrored part',()=>{
      const newID=idFor(pack.parts,p.id+'-mirror');
      editPart((source,draft)=>{
        const parent=draft.parts.find(other=>other.id===source.parent);
        const partner=makePart(newID,source.role,parent.symmetry??parent.id,source.faces.front.texture);
        partner.faces=structuredClone(source.faces);
        source.symmetry=partner.id; partner.symmetry=source.id;
        draft.parts.push(partner);
      },{structure:true});
    })
  ]));
  const canRemove=p.parent!==null && !pack.parts.some(other=>other.parent===p.id) && !pack.sockets.some(s=>s.parent===p.id)
    && !pack.chains.some(c=>c.role==='arm' && c.parts.includes(p.id)) && pack.aim?.part!==p.id;
  if (p.parent!==null) controls.push(button('Remove part',()=>{
    change(draft=>{
      draft.parts=draft.parts.filter(other=>other.id!==p.id);
      const partner=draft.parts.find(other=>other.id===p.symmetry);
      if (partner) delete partner.symmetry;
      draft.movement.wings=draft.movement.wings.filter(w=>w.part!==p.id);
      draft.gait.swings=draft.gait.swings.filter(w=>w.joint!==p.id);
    },{ground:true,structure:true});
    selected=p.parent; redraw();
  },!canRemove));
  return controls;
}
function positive(values) {
  if (values.some(x=>x<=0)) throw Error('All values must be positive');
  return values;
}
function facesPanel() {
  const p=part();
  if (!p) return [note('Select a part to edit its faces.')];
  const uv=p.faces[face];
  const update=fn=>editPart(part=>fn(part.faces[face]),{ground:false,mirror:mirrorUV});
  const image=images.get(uv.texture);
  const [x,y,w,h]=uv.rect;
  const swatch=thumb(image?.src??'');
  swatch.style.backgroundSize=(44*96/w)+'px '+(44*64/h)+'px';
  swatch.style.backgroundPosition=(-44*x/w)+'px '+(-44*y/h)+'px';
  return [el('h2',{textContent:p.id+' faces'}),
    label('Face',select(faces,face,value=>{face=value; redraw();})),
    label('Texture',select(pack.textures.map(t=>t.id),uv.texture,value=>update(u=>u.texture=value))),
    group('Atlas rectangle',[
      label('32 × 32 panel',select([['','Custom rectangle'],...faces.map((name,i)=>[i,name])],
        String(faces.findIndex((_,i)=>faceRect(i).every((n,j)=>n===uv.rect[j]))).replace('-1',''),
        value=>{if(value!=='')update(u=>u.rect=faceRect(Number(value)));})),
      vector('Pixels from top left',uv.rect,rect=>{
        if (rect.some(n=>!Number.isInteger(n)) || rect[0]<0 || rect[1]<0 || rect[2]<=0 || rect[3]<=0 ||
          rect[0]+rect[2]>96 || rect[1]+rect[3]>64) throw Error('Rectangle must fit within 96 × 64');
        update(u=>u.rect=rect);
      },['left','top','width','height']),
      swatch
    ]),
    label('Clockwise rotation',select([0,90,180,270],uv.rotation,value=>update(u=>u.rotation=Number(value)))),
    checkBox('Flip U',uv.flip_u,value=>update(u=>u.flip_u=value)),
    checkBox('Flip V',uv.flip_v,value=>update(u=>u.flip_v=value))];
}
function thumb(url,whole=false) {
  const node=el('div',{className:'atlas'});
  if (url) {
    node.style.backgroundImage='url("'+url+'")';
    node.style.backgroundSize=whole?'contain':'132px 88px';
    if (whole) node.style.backgroundPosition='center';
  }
  return node;
}
function itemPicker(current,update,optional=false) {
  const search=el('input',{type:'search',placeholder:'Search items by name'});
  search.setAttribute('aria-label','Search items by name');
  const chooser=el('select');
  chooser.setAttribute('aria-label','Catalog item');
  const icon=thumb('');
  function fill() {
    const needle=search.value.trim().toLocaleLowerCase();
    const matches=[...catalog.values()].filter(item=>item.id===current || item.name.toLocaleLowerCase().includes(needle))
      .sort((a,b)=>a.name.localeCompare(b.name) || a.id-b.id);
    chooser.replaceChildren(
      ...(optional?[el('option',{value:'',textContent:'No default item'})]:[]),
      ...matches.map(item=>el('option',{value:item.id,textContent:item.name+' · '+item.id})));
    chooser.value=current??'';
    const item=catalog.get(current);
    icon.style.backgroundImage=item?'url("'+catalogURL(item)+'")':'none';
    icon.title=item?.name??'';
  }
  search.oninput=fill;
  chooser.onchange=()=>act(()=>update(chooser.value===''?undefined:Number(chooser.value)));
  fill();
  return el('div',{className:'picker'},[search,chooser,icon]);
}
function socketsPanel() {
  const nodes=[el('h2',{textContent:'Weapon sockets'})];
  for (const s of pack.sockets) {
    const update=fn=>change(draft=>fn(draft.sockets.find(other=>other.id===s.id),draft));
    nodes.push(group(s.id,[
      label('Socket ID',field(s.id,id=>update((socket,draft)=>{
        if (!validID(id) || draft.sockets.some(other=>other!==socket && other.id===id)) throw Error('Choose a unique socket ID');
        if (draft.primary_attack_socket===socket.id) draft.primary_attack_socket=id;
        if (draft.attack?.socket===socket.id) draft.attack.socket=id;
        socket.id=id;
      }))),
      label('Parent part',select(pack.parts.map(p=>p.id),s.parent,value=>update(socket=>socket.parent=value))),
      vector('Local position',s.transform.translation,value=>update(socket=>socket.transform.translation=value)),
      vector('Local orientation',s.transform.rotation,value=>update(socket=>socket.transform.rotation=unit(value))),
      itemPicker(s.default_item_id,value=>update(socket=>{
        if (value===undefined) delete socket.default_item_id; else socket.default_item_id=value;
        loadIcon(value);
      }),true),
      groupBar(button(s.id===pack.primary_attack_socket?'Primary attack socket':'Make primary',()=>update((socket,draft)=>{
        draft.primary_attack_socket=socket.id;
        draft.attack={joint:socket.parent,socket:socket.id,axis:[1,0,0],seconds:.9,peak:.45,from:-25,to:95};
        if (draft.parts.find(p=>p.id===socket.parent).parent===null) draft.attack=null;
      }),s.id===pack.primary_attack_socket),button('Remove',()=>update((socket,draft)=>{
        draft.sockets=draft.sockets.filter(other=>other!==socket);
        if (draft.primary_attack_socket===socket.id) {draft.primary_attack_socket=null; draft.attack=null;}
      })))
    ]));
  }
  nodes.push(button('Add socket to selected part',()=>change(draft=>{
    draft.sockets.push({id:idFor(draft.sockets,'socket'),parent:selected,transform:origin()});
  }),!part()));
  return nodes;
}
function dropsPanel() {
  const nodes=[el('h2',{textContent:'Loot drops'}),
    checkBox('Drop equipped items on death',pack.drop_equipped,value=>change(draft=>draft.drop_equipped=value))];
  pack.drops.forEach((d,i) => {
    const update=fn=>change(draft=>fn(draft.drops[i],draft));
    nodes.push(group('Drop '+(i+1),[
      itemPicker(d.item_id,value=>update(row=>row.item_id=value)),
      label('Minimum quantity',field(d.min_quantity,value=>update(row=>row.min_quantity=value),'number')),
      label('Maximum quantity',field(d.max_quantity,value=>update(row=>row.max_quantity=value),'number')),
      label('Chance (0–1)',field(d.chance,value=>update(row=>row.chance=value),'number')),
      button('Remove drop',()=>update((_,draft)=>draft.drops.splice(i,1)))
    ]));
  });
  nodes.push(button('Add drop',()=>change(draft=>draft.drops.push({
    item_id:catalog.keys().next().value,min_quantity:1,max_quantity:1,chance:1})),!catalog.size));
  return nodes;
}
function rigPanel() {
  const m=pack.movement, g=pack.gait, c=pack.collision;
  const numeric=(text,obj,key,update)=>label(text,field(obj[key],value=>update(key,value),'number'));
  const collision=(key,value)=>change(d=>d.collision[key]=value);
  const gait=(key,value)=>change(d=>d.gait[key]=value);
  const air=(key,value)=>change(d=>d.movement[key]=value);
  const nodes=[el('h2',{textContent:'Movement and collision'}),
    group('Collision',[
      label('Shape',select(['cylinder','box'],c.box?'box':'cylinder',value=>change(d=>{
        d.collision=value==='box'?{height:c.height,box:[.8,.8]}:{height:c.height,radius:.4};
      }))),
      numeric('Height',c,'height',(key,v)=>collision(key,positive([v])[0])),
      c.box?vector('Width and depth',c.box,v=>collision('box',positive(v)),['X','Z'])
        :numeric('Radius',c,'radius',(key,v)=>collision(key,positive([v])[0]))
    ]),
    group('Hover and flight',[
      numeric('Height',m,'height',air),numeric('Bob amplitude',m,'bob_amplitude',air),numeric('Bob frequency (Hz)',m,'bob_hz',air),
      button('Add selected wing to flap',()=>change(d=>d.movement.wings.push({
        part:selected,axis:[0,0,1],degrees:30,hz:2,phase:0
      })),part()?.role!=='wing' || m.wings.some(w=>w.part===selected))
    ]),
    ...m.wings.map((w,i)=>{
      const update=(key,value)=>change(d=>d.movement.wings[i][key]=value);
      return group(w.part+' flap',[
        vector('Local flap axis',w.axis,v=>update('axis',unit(v))),numeric('Amplitude (°)',w,'degrees',update),
        numeric('Frequency (Hz)',w,'hz',update),numeric('Phase (°)',w,'phase',update),
        button('Remove flap',()=>change(d=>d.movement.wings.splice(i,1)))
      ]);
    }),
    group('Walk cycle',[
      numeric('Cycle (seconds)',g,'cycle_seconds',gait),numeric('Stance fraction',g,'stance',gait),
      vector('Floor travel per cycle',g.travel,v=>gait('travel',v)),
      groupBar(button('Alternate biped',()=>change(d=>{
        d.gait.legs.forEach((l,i)=>l.phase=i*180);
      }),g.legs.length!==2),button('Diagonal trot',()=>change(d=>{
        for (const l of d.gait.legs) {
          const chain=d.chains.find(c=>c.id===l.chain);
          if (!chain.side || !chain.region) throw Error('Set a side and fore/hind label on each leg first');
          l.phase=(chain.side==='left')===(chain.region==='fore')?0:180;
        }
      }),g.legs.length!==4)),
      button('Add selected joint swing',()=>change(d=>d.gait.swings.push({joint:selected,axis:[1,0,0],phase:0,degrees:20})),
        !part()?.parent || part().role==='leg' || g.swings.some(s=>s.joint===selected))
    ]),
    ...g.swings.map((s,i)=>{
      const update=(key,value)=>change(d=>d.gait.swings[i][key]=value);
      return group(s.joint+' walk swing',[
        vector('Local swing axis',s.axis,v=>update('axis',unit(v))),numeric('Amplitude (°)',s,'degrees',update),
        numeric('Phase (°)',s,'phase',update),button('Remove swing',()=>change(d=>d.gait.swings.splice(i,1)))
      ]);
    }),
    ...g.legs.map((entry,i)=>{
      const chain=pack.chains.find(c=>c.id===entry.chain);
      const update=(key,value)=>change(d=>d.gait.legs[i][key]=value);
      const labelChain=(key,value)=>change(d=>{
        const c=d.chains.find(c=>c.id===entry.chain);
        if (value) c[key]=value; else delete c[key];
      });
      return group(entry.chain+' gait',[
        label('Side',select(['','left','right'],chain?.side??'',v=>labelChain('side',v))),
        label('Region',select(['','fore','hind'],chain?.region??'',v=>labelChain('region',v))),
        label('Swing joint',select(chain?.parts??[],entry.joint,v=>update('joint',v))),
        numeric('Phase (°)',entry,'phase',update),numeric('Stride (blocks)',entry,'stride',update),
        vector('Stride axis',entry.stride_axis,v=>update('stride_axis',unit(v))),
        numeric('Lift (blocks)',entry,'lift',update),numeric('Swing (°)',entry,'degrees',update),
        vector('Local swing axis',entry.axis,v=>update('axis',unit(v)))
      ]);
    })];
  if (pack.attack) {
    const a=pack.attack;
    const update=(key,value)=>change(d=>d.attack[key]=value);
    const ancestors=[];
    let p=pack.parts.find(p=>p.id===pack.sockets.find(s=>s.id===a.socket)?.parent);
    while(p && p.parent!==null) { ancestors.push(p.id); p=pack.parts.find(other=>other.id===p.parent); }
    nodes.push(group('Attack · '+a.socket,[
      label('Swing joint',select(ancestors,a.joint,v=>update('joint',v))),
      vector('Local attack axis',a.axis,v=>update('axis',unit(v))),
      numeric('Duration (seconds)',a,'seconds',update),numeric('Peak fraction',a,'peak',update),
      numeric('Start angle (°)',a,'from',update),numeric('Peak angle (°)',a,'to',update)
    ]));
  } else if (pack.primary_attack_socket) {
    nodes.push(button('Add primary socket swing',()=>change(d=>{
      const s=d.sockets.find(s=>s.id===d.primary_attack_socket);
      d.attack={joint:s.parent,socket:s.id,axis:[1,0,0],seconds:.9,peak:.45,from:-25,to:95};
    })));
  }
  const advanced=el('textarea',{value:JSON.stringify({chains:pack.chains.filter(c=>c.role==='arm'),
    aim:pack.aim??null,tuning:pack.tuning??{}},null,2)});
  advanced.setAttribute('aria-label','Arm chains, aim and tuning JSON');
  nodes.push(group('Arm chains, aim and tuning JSON',[advanced,button('Apply JSON',()=>{
    const next=JSON.parse(advanced.value);
    if (!Array.isArray(next.chains) || next.chains.some(c=>c.role!=='arm')) throw Error('Expected an array of arm chains');
    change(d=>{
      d.chains=[...legChains(d),...next.chains];
      if (next.aim==null) delete d.aim; else d.aim=next.aim;
      d.tuning=next.tuning;
      validate(d,[...catalog.values()]);
    });
  })]));
  return nodes;
}

function validID(id) { return /^[a-z][a-z0-9_-]{0,63}$/.test(id); }
function catalogURL(item) { return 'catalog/'+item.texture.split('/').map(encodeURIComponent).join('/'); }
async function loadIcon(id) {
  const item=catalog.get(id);
  if (!item || icons.has(id)) return;
  const image=new Image();
  image.src=catalogURL(item);
  try {
    await image.decode();
    if (item.material_id!==0) {icons.set(id,image); return;}
    // Standalone item atlases are captured over a solid black framebuffer.
    const canvas=document.createElement('canvas');
    canvas.width=image.width; canvas.height=image.height;
    const context=canvas.getContext('2d');
    context.drawImage(image,0,0);
    const pixels=context.getImageData(0,0,canvas.width,canvas.height);
    for (let i=0;i<pixels.data.length;i+=4) {
      if (pixels.data[i]===0 && pixels.data[i+1]===0 && pixels.data[i+2]===0) pixels.data[i+3]=0;
    }
    context.putImageData(pixels,0,0);
    icons.set(id,canvas);
  } catch { /* Unavailable catalog thumbnail. */ }
}
async function fetchOK(path) {
  const response=await fetch(path);
  if (!response.ok) throw Error('Could not load '+path);
  return response;
}
async function decodePNG(blob) {
  const header=new Uint8Array(await blob.slice(0,24).arrayBuffer());
  if (header.length!==24 || [137,80,78,71,13,10,26,10].some((v,i)=>v!==header[i]))
    throw Error('Expected a PNG texture');
  const url=URL.createObjectURL(blob);
  try {
    const image=new Image();
    image.src=url;
    await image.decode();
    if (image.naturalWidth!==96 || image.naturalHeight!==64) throw Error('Texture must be exactly 96 × 64 pixels');
    return image;
  } catch (error) {
    URL.revokeObjectURL(url); throw error;
  }
}
async function install(manifest,readTexture) {
  validate(manifest,[...catalog.values()]);
  const nextImages=new Map(), nextFiles=new Map();
  try {
    for (const texture of manifest.textures) {
      const file=await readTexture(texture.path);
      if (!file) throw Error('Missing PNG '+texture.path);
      nextImages.set(texture.id,await decodePNG(file));
      nextFiles.set(texture.id,file);
    }
  } catch (error) {
    for (const image of nextImages.values()) URL.revokeObjectURL(image.src);
    throw error;
  }
  for (const image of images.values()) URL.revokeObjectURL(image.src);
  pack=manifest; files=nextFiles; images=nextImages;
  selected=pack.parts[0]?.id;
  state.mode=defaultMode(); time=0; saved=revision=0;
  for (const s of pack.sockets) loadIcon(s.default_item_id);
  redraw(); status('Loaded '+pack.name);
}
function mayReplace() { return revision===saved || confirm('Discard unsaved changes to this mob?'); }
async function openSample(id) {
  const path='samples/'+id+'/';
  await install(await (await fetchOK(path+'mob.json')).json(),async file=>(await fetchOK(path+file)).blob());
}
async function openFolder(entries) {
  const map=new Map();
  for (const file of entries) map.set(file.webkitRelativePath.split('/').slice(1).join('/'),file);
  const manifest=map.get('mob.json');
  if (!manifest) throw Error('Select the pack directory containing mob.json');
  await install(JSON.parse(await manifest.text()),path=>map.get(path));
}
async function withLoad(fn) {
  if (loading) return;
  loading=true;
  try {await fn();}
  finally {loading=false;}
}
async function exportPack() {
  const snapshot=structuredClone(pack), snapshotFiles=new Map(files), snapshotRevision=revision;
  validate(snapshot,[...catalog.values()]);
  for (const t of snapshot.textures) if (!snapshotFiles.has(t.id)) throw Error('Missing PNG '+t.path);
  if (!window.showDirectoryPicker) throw Error('Folder export requires Microsoft Edge or Chrome on localhost');
  const destination=await showDirectoryPicker({mode:'readwrite'});
  const folderName=snapshot.id+'-'+new Date().toISOString().replace(/[:.]/g,'-');
  const folder=await destination.getDirectoryHandle(folderName,{create:true});
  async function write(path,content) {
    const segments=path.split('/');
    const name=segments.pop();
    let dir=folder;
    for (const segment of segments) dir=await dir.getDirectoryHandle(segment,{create:true});
    const handle=await dir.getFileHandle(name,{create:true});
    const stream=await handle.createWritable();
    await stream.write(content);
    await stream.close();
  }
  for (const t of snapshot.textures) await write(t.path,snapshotFiles.get(t.id));
  await write('mob.json',JSON.stringify(snapshot,null,2)+'\n');
  if (pack.id===snapshot.id && snapshotRevision===revision) saved=snapshotRevision;
  status('Exported '+folderName);
}

async function start() {
  const data=await (await fetchOK('catalog/catalog.json')).json();
  if (data.schema!==2 || !Array.isArray(data.items)) throw Error('Expected catalog schema 2 items');
  for (const item of data.items) {
    if (catalog.has(item.id)) throw Error('Duplicate catalog ID '+item.id);
    catalog.set(item.id,item);
  }
  await openSample($('sample').value);
  $('role').replaceChildren(...roles.map(role=>el('option',{value:role,textContent:role})));
  $('name').onchange=()=>act(()=>change(d=>d.name=$('name').value));
  $('mob-id').onchange=()=>act(()=>change(d=>d.id=$('mob-id').value));
  $('fit').onclick=()=>act(()=>change(()=>{},{ground:true}));
  $('flying').onchange=()=>act(()=>change(d=>d.movement.type=movementType(d,$('flying').checked),{ground:true}));
  $('add').onclick=()=>act(()=>{
    const role=$('role').value;
    const id=idFor(pack.parts,role);
    change(d=>{
      const root=d.parts.find(p=>p.parent===null);
      if (!root && role!=='body') throw Error('Add a body first');
      if (!d.textures.length) throw Error('Add a 96 × 64 PNG first');
      const part=makePart(id,role,root?.id??null,d.textures[0].id);
      if (root) {
        part.transform.translation=[role==='leg'?.2:0,root.center[1]+(role==='leg'?-.2:.35),0];
        if (role==='leg') part.center[1]=-.175;
      }
      d.parts.push(part);
    },{structure:true,ground:true});
    selected=id; redraw();
  });
  $('sample').onchange=()=>act(()=>withLoad(async()=>{
    const id=$('sample').value;
    if (!mayReplace()) { $('sample').value=pack.id; return; }
    await openSample(id);
  }));
  $('new').onclick=()=>act(()=>{
    if (loading || !mayReplace()) return;
    const first=pack.textures.find(t=>files.has(t.id));
    if (!first) throw Error('Add a PNG texture first');
    const draft=makePack('new-mob','New mob');
    draft.textures=[{...first}];
    const body=makePart('body','body',null,first.id);
    body.dimensions=[.65,.6,.45]; body.center=[0,.55,0];
    draft.parts=[body]; draft.visual_bounds=bounds(draft);
    const png=files.get(first.id);
    return withLoad(async()=>{await install(draft,()=>png); revision=1; status('New mob with the current texture');});
  });
  $('import').onclick=()=>{ if (!loading && mayReplace()) $('folder').click(); };
  $('folder').onchange=()=>act(()=>withLoad(async()=>{
    const entries=[...$('folder').files];
    $('folder').value='';
    if (entries.length) await openFolder(entries);
  }));
  $('export').onclick=()=>act(()=>withLoad(exportPack));
  $('add-texture').onclick=()=>$('texture-file').click();
  $('texture-file').onchange=()=>act(()=>withLoad(async()=>{
    const input=$('texture-file');
    const file=input.files[0]; input.value='';
    if (!file) return;
    const image=await decodePNG(file);
    const stem=file.name.toLowerCase().replace(/\.png$/,'').replace(/[^a-z0-9_-]/g,'-').slice(0,40);
    const id=idFor(pack.textures,'tex-'+stem);
    files.set(id,file); images.set(id,image);
    change(d=>d.textures.push({id,path:id+'.png'}));
  }));
  for (const [key,id] of [['showCollision','bounds'],['showJoints','joints'],['showEquipment','equipment']])
    $(id).onchange=()=>state[key]=$(id).checked;
  $('pause').onclick=()=>{paused=!paused; $('pause').textContent=paused?'Play':'Pause';};
  $('tabs').onclick=e=>{if(e.target.dataset.tab){tab=e.target.dataset.tab; redraw();}};
  const canvas=$('view');
  canvas.onpointerdown=e=>canvas.setPointerCapture(e.pointerId);
  canvas.onpointermove=e=>{
    if (!canvas.hasPointerCapture(e.pointerId)) return;
    state.yaw+=e.movementX*.009;
    state.pitch=Math.min(1.48,Math.max(-1.48,state.pitch+e.movementY*.008));
  };
  canvas.addEventListener('wheel',e=>{
    e.preventDefault();
    state.zoom=Math.max(.32,Math.min(4,state.zoom*Math.exp(-e.deltaY*.001)));
  },{passive:false});
  window.addEventListener('beforeunload',e=>{if (saved!==revision) e.preventDefault();});
  let last=performance.now(), lastProblem;
  function frame(now) {
    if (!paused) time+=Math.min(.05,(now-last)/1000);
    last=now;
    try {
      render(canvas,pack,images,icons,state,time);
      lastProblem=undefined;
    } catch (error) {
      if (lastProblem!==error.message) status(error.message,true);
      lastProblem=error.message;
    }
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);
}
act(start);
