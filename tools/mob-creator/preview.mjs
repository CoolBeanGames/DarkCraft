import { add, mul, sub, point, evaluate, faces, feet } from './model.mjs';

const dot = (a,b) => a.reduce((s,x,i) => s+x*b[i],0);
// Outward winding, top-left, top-right, bottom-right, bottom-left.
const corners = [[2,3,1,0],[6,7,3,2],[7,6,4,5],[0,1,5,4],[6,2,0,4],[3,7,5,1]];
const shades = [0,.03,.20,.29,.18,.10];
const tinted = new WeakMap();

function shadeImage(image,shade) {
  if (!shade) return image;
  if (!tinted.has(image)) tinted.set(image,new Map());
  const variants=tinted.get(image);
  if (!variants.has(shade)) {
    const canvas=document.createElement('canvas');
    canvas.width=image.width; canvas.height=image.height;
    const ctx=canvas.getContext('2d');
    ctx.drawImage(image,0,0);
    ctx.globalCompositeOperation='source-atop';
    ctx.fillStyle='rgba(9,19,15,'+shade+')';
    ctx.fillRect(0,0,canvas.width,canvas.height);
    variants.set(shade,canvas);
  }
  return variants.get(shade);
}

function textureQuad(ctx,quad,image,uv) {
  let ordering = [0,1,2,3];
  const turns = uv.rotation/90;
  ordering = ordering.map(i => (i+turns)%4);
  if (uv.flip_u) ordering = [ordering[1],ordering[0],ordering[3],ordering[2]];
  if (uv.flip_v) ordering = [ordering[3],ordering[2],ordering[1],ordering[0]];
  const [a,b,,d] = ordering.map(i => quad[i]);
  const [x,y,w,h] = uv.rect;
  ctx.save();
  ctx.transform((b[0]-a[0])/w,(b[1]-a[1])/w,(d[0]-a[0])/h,(d[1]-a[1])/h,a[0],a[1]);
  ctx.imageSmoothingEnabled=false;
  ctx.drawImage(image,x,y,w,h,0,0,w,h);
  ctx.restore();
}

export function render(canvas,pack,textures,icons,state,time) {
  const ratio = Math.min(devicePixelRatio,2);
  const w = Math.round(canvas.clientWidth*ratio), h = Math.round(canvas.clientHeight*ratio);
  if (canvas.width!==w || canvas.height!==h) { canvas.width=w; canvas.height=h; }
  const ctx = canvas.getContext('2d');
  const gradient = ctx.createLinearGradient(0,0,0,h);
  gradient.addColorStop(0,'#26352f'); gradient.addColorStop(1,'#101a17');
  ctx.fillStyle=gradient; ctx.fillRect(0,0,w,h);
  const cy = Math.cos(state.yaw), sy = Math.sin(state.yaw), cp = Math.cos(state.pitch), sp = Math.sin(state.pitch);
  const right = [cy,0,sy], up = [-sy*sp,cp,cy*sp], depth = [sy*cp,sp,-cy*cp];
  const extent = Math.max(1.8,...sub(pack.visual_bounds.max,pack.visual_bounds.min));
  const scale = Math.min(w*.68,h*.60)/extent*state.zoom;
  const focus = [(pack.visual_bounds.min[0]+pack.visual_bounds.max[0])/2,
    (Math.max(pack.visual_bounds.max[1],1)+((state.mode==='hover'||state.mode==='fly')?pack.movement.height:0))*.55,0];
  const p3 = v => {
    const d=sub(v,focus);
    return [w*.5+dot(right,d)*scale,h*.53-dot(up,d)*scale,dot(depth,d)];
  };
  const line = (a,b,color,width=1) => {
    const p=p3(a), q=p3(b);
    ctx.beginPath(); ctx.moveTo(p[0],p[1]); ctx.lineTo(q[0],q[1]);
    ctx.strokeStyle=color; ctx.lineWidth=width*ratio; ctx.stroke();
  };
  const grid = Math.min(12,Math.max(3,Math.ceil(extent)));
  const cycle = state.mode==='walk' ? time/pack.gait.cycle_seconds : 0;
  const gridOffset = pack.gait.travel.map(value => ((value*cycle)%1+1)%1);
  for (let i=-grid;i<=grid;i++) {
    line([i+gridOffset[0],0,-grid],[i+gridOffset[0],0,grid],i===0&&!cycle?'#75a8ae88':'#a7c2a629');
    line([-grid,0,i+gridOffset[2]],[grid,0,i+gridOffset[2]],i===0&&!cycle?'#bb7f5e88':'#a7c2a629');
  }
  const pose = evaluate(pack,state.mode,time);
  const vertices = [];
  const put = (part,matrix,selected,imageOverride) => {
    const cube = Array.from({length:8},(_,i) => p3(point(matrix,part.center.map((x,j) => x+(i&(1<<j)?1:-1)*part.dimensions[j]/2))));
    corners.forEach((indices,index) => {
      const quad = indices.map(i => cube[i]);
      const [a,b,,d] = quad;
      if ((b[0]-a[0])*(d[1]-a[1])-(b[1]-a[1])*(d[0]-a[0])<=0) return;
      const uv = part.faces?.[faces[index]] ?? imageOverride?.uv;
      vertices.push({quad,index,selected,uv,image:imageOverride?.image ?? textures.get(uv?.texture),
        depth:quad.reduce((sum,p) => sum+p[2],0)/4});
    });
  };
  for (const part of pack.parts) put(part,pose.parts.get(part.id),part.id===state.selected);
  for (const socket of pack.sockets) {
    const image = icons.get(socket.default_item_id);
    if (image && state.showEquipment) {
      const rect = image.width===96 && image.height===64 ? [0,0,32,32] : [0,0,image.width,image.height];
      const parent = pose.sockets.get(socket.id);
      const card = [[-.21,.27,0],[.21,.27,0],[.21,-.15,0],[-.21,-.15,0]].map(v=>p3(point(parent,v)));
      const [a,b,,d]=card;
      const back=(b[0]-a[0])*(d[1]-a[1])-(b[1]-a[1])*(d[0]-a[0])<0;
      const quad=back?[b,a,d,card[2]]:card;
      vertices.push({quad,index:0,uv:{rect,rotation:0,flip_u:false,flip_v:false},image,equipment:true,
        depth:quad.reduce((sum,p)=>sum+p[2],0)/4});
    }
  }
  vertices.sort((a,b) => a.depth-b.depth);
  for (const face of vertices) {
    const {quad,selected,index,image,uv,equipment}=face;
    ctx.beginPath();
    quad.forEach(([x,y],i) => i?ctx.lineTo(x,y):ctx.moveTo(x,y)); ctx.closePath();
    if (!equipment && (!image || !uv)) {
      ctx.fillStyle='#7d9180'; ctx.fill();
    }
    if (image && uv) textureQuad(ctx,quad,equipment?image:shadeImage(image,shades[index]),uv);
    if (!equipment) {
      ctx.strokeStyle=selected?'#f6bd78':'#161f1b9e'; ctx.lineWidth=(selected?1.65:.85)*ratio; ctx.stroke();
    }
  }
  function marker(v,color,label) {
    const [x,y]=p3(v);
    ctx.beginPath(); ctx.arc(x,y,4*ratio,0,2*Math.PI);
    ctx.fillStyle=color; ctx.fill();
    if (label) {
      ctx.font=11*ratio+'px monospace'; ctx.fillText(label,x+8*ratio,y-6*ratio);
    }
  }
  if (state.showCollision) {
    const {radius,box,height}=pack.collision;
    const root=pack.parts.find(p=>p.parent===null);
    const lift=root ? pose.parts.get(root.id).p[1] : 0;
    const ring = box ? [[-box[0]/2,-box[1]/2],[box[0]/2,-box[1]/2],[box[0]/2,box[1]/2],[-box[0]/2,box[1]/2]]
      : Array.from({length:24},(_,i) => [radius*Math.cos(i*Math.PI/12),radius*Math.sin(i*Math.PI/12)]);
    ring.forEach(([x,z],i) => {
      const [a,b]=ring[(i+1)%ring.length];
      for (const y of [lift,lift+height]) line([x,y,z],[a,y,b],'#85d6d4bb');
      if (box || i%6===0) line([x,lift,z],[x,lift+height,z],'#85d6d4bb');
    });
  }
  if (state.showJoints) {
    const active=pose.parts.get(state.selected);
    if (active) {
      const parentId=pack.parts.find(part=>part.id===state.selected).parent;
      const parent=pose.parts.get(parentId);
      if (parent) {
        line(parent.p,active.p,'#d9bd8dbb');
        marker(parent.p,'#d9bd8d','parent');
      }
      line(active.p,point(active,[.13,0,0]),'#f19683',1.5);
      line(active.p,point(active,[0,.13,0]),'#a8e7a2',1.5);
      line(active.p,point(active,[0,0,-.13]),'#84dddd',1.5);
      marker(active.p,'#ffc985','pivot');
    }
    for (const [id,matrix] of pose.sockets) {
      marker(matrix.p,'#84dddd',id);
      line(matrix.p,point(matrix,[0,0,-.18]),'#84dddd',2);
    }
    if (pack.aim) marker(point(pose.parts.get(pack.aim.part),pack.aim.position),'#ffdca9','aim');
    if (pack.movement.type==='grounded') for (const f of feet(pack,pose.parts))
      marker(f.position,Math.abs(f.position[1])<1e-6?'#a8e7a2':'#f1ab73',null);
  }
}
