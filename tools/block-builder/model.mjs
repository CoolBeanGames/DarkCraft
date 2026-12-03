import faces from './faces.mjs';

export const sides = ['front','top','back','bottom','left','right'];
export const sideInfo = Object.fromEntries(faces.map(f => [f.name, f]));
export const epsilon = 1e-7;
export const add = (a,b) => a.map((x,i) => x+b[i]);
export const sub = (a,b) => a.map((x,i) => x-b[i]);
export const scale = (a,k) => a.map(x => x*k);
export const dot = (a,b) => a.reduce((sum,x,i) => sum+x*b[i],0);
export const cross = ([x,y,z],[a,b,c]) => [y*c-z*b,z*a-x*c,x*b-y*a];
export const unit = a => scale(a,1/Math.hypot(...a));
const mul = (a,b) => a.map((x,i) => x*b[i]);
const near = (a,b) => Math.abs(a-b) <= epsilon;
const equal = (a,b) => Array.isArray(a) && a.length === b.length &&
    a.every((x,i) => Number.isFinite(x) && near(x,b[i]));
const vector = (v,n) => Array.isArray(v) && v.length === n && v.every(Number.isFinite);
const positive = v => vector(v,3) && v.every(x => x > 0);
const id = s => typeof s === 'string' && /^[a-zA-Z0-9][a-zA-Z0-9._-]*$/.test(s);
const label = s => typeof s === 'string' && !!s.trim();
const unique = (set,value) => id(value) && !set.has(value) && !!set.add(value);
const require = (ok, message) => { if (!ok) throw Error(message); };

export const basis = {units:'block', right:'+X', up:'+Y', front:'-Z'};
export const envelope = ([w,h,d]) => [-w/2,0,-d/2,w/2,h,d/2];
export const tile = side => [...sideInfo[side].panel.map(n => n*32),32,32];
export const faceId = (part,side) => part.id + '.' + side;
export const portId = face => 'port.' + face.id;

export function quaternion(degrees) {
    const [x,y,z] = degrees.map(a => a*Math.PI/360);
    const [sx,sy,sz] = [x,y,z].map(Math.sin), [cx,cy,cz] = [x,y,z].map(Math.cos);
    return unit([sx*cy*cz-cx*sy*sz,cx*sy*cz+sx*cy*sz,
        cx*cy*sz-sx*sy*cz,cx*cy*cz+sx*sy*sz]);
}

export function euler([x,y,z,w]) {
    const pitch = 2*(w*y-z*x);
    const angles = Math.abs(pitch) >= 1-1e-12
        ? [0,Math.sign(pitch)*Math.PI/2,Math.atan2(2*(w*z-x*y),1-2*(x*x+z*z))]
        : [Math.atan2(2*(w*x+y*z),1-2*(x*x+y*y)),Math.asin(pitch),
            Math.atan2(2*(w*z+x*y),1-2*(y*y+z*z))];
    return angles.map(v => v*180/Math.PI);
}

export function rotate(q,v) {
    const axis = q.slice(0,3), t = scale(cross(axis,v),2);
    return add(add(v,scale(t,q[3])),cross(axis,t));
}

export function point(part,corner) {
    const local = add(part.center, mul(part.dimensions,corner.map(n => n-.5)));
    return add(part.translation,rotate(part.orientation,mul(local,part.scale)));
}

const unitCorners = Array.from({length:8},(_,i) => [i&1,(i>>1)&1,i>>2]);
export const corners = part => unitCorners.map(c => point(part,c));

export function bounds(parts) {
    if (!parts.length) return null;
    const result = [Infinity,Infinity,Infinity,-Infinity,-Infinity,-Infinity];
    for (const part of parts) for (const p of corners(part)) {
        for (let i=0;i<3;i++) {
            result[i] = Math.min(result[i],p[i]);
            result[i+3] = Math.max(result[i+3],p[i]);
        }
    }
    return result;
}

function validateTransform(part) {
    require(positive(part.dimensions) && positive(part.scale) && vector(part.center,3) &&
        vector(part.translation,3) && vector(part.orientation,4) &&
        near(Math.hypot(...part.orientation),1), 'Invalid transform on ' + part.name);
}

function fit(parts, limits) {
    for (const part of parts) {
        require(corners(part).every(p => p.every((v,i) => Number.isFinite(v) &&
            v >= limits[i]-epsilon && v <= limits[i+3]+epsilon)),
        part.name + ' (' + part.id + ') exceeds the authoring box.');
    }
}

export function settle(model) {
    require(positive(model.size), 'Enter a positive width, height and depth.');
    for (const part of model.parts) validateTransform(part);
    const current = bounds(model.parts);
    if (current) for (const part of model.parts) part.translation[1] -= current[1];
    fit(model.parts,envelope(model.size));
    return model;
}

export function uv(face, [u,v]) {
    if (face.flipU) u = 1-u;
    if (face.flipV) v = 1-v;
    // Inverse lookup makes the displayed artwork rotate clockwise.
    for (let i=0;i<face.rotation/90;i++) [u,v] = [v,1-u];
    const [x,y,w,h] = face.rect;
    return [(x+.5+u*(w-1))/96,(y+.5+v*(h-1))/64];
}

export function port(part, face) {
    const side = sideInfo[face.side];
    const normal = unit(rotate(part.orientation,side.normal));
    const blockSide = sides.find(s => equal(normal,sideInfo[s].normal));
    const center = point(part,side.normal.map(n => (n+1)/2));
    return {id:face.port.id, name:face.port.name, part:part.id, face:face.id,
        tags:[...face.tags],center,normal,...(blockSide ? {blockSide} : {})};
}

export function createPart(id,name,dimensions,texture) {
    const part = {id,name,dimensions,center:[0,0,0],translation:[0,dimensions[1]/2,0],
        orientation:[0,0,0,1],scale:[1,1,1]};
    part.faces = sides.map(side => ({id:faceId(part,side),side,
        material:{texture,rect:tile(side),rotation:0,flipU:false,flipV:false},tags:[]}));
    return part;
}

export function copyPart(source,id,mirror = false) {
    const part = structuredClone(source);
    part.id = id;
    part.name += mirror ? ' mirror' : ' copy';
    if (mirror) {
        part.translation[0] *= -1;
        part.center[0] *= -1;
        part.orientation[1] *= -1;
        part.orientation[2] *= -1;
    }
    for (const face of part.faces) {
        if (mirror && ['left','right'].includes(face.side))
            face.side = face.side === 'left' ? 'right' : 'left';
        if (mirror) {
            face.material.flipU = !face.material.flipU;
        }
        face.id = faceId(part,face.side);
        if (face.port) face.port.id = portId(face);
    }
    return part;
}

export function createModel(key,name,size) {
    return {format:'darkcraft-block',version:1,key,name,basis:{...basis},
        anchor:[0,0,0],size,parts:[],textures:[]};
}

export function manifest(model) {
    const updated = structuredClone(model);
    updated.authoredBounds = envelope(model.size);
    updated.visualBounds = bounds(model.parts);
    updated.ports = model.parts.flatMap(p => p.faces.filter(f => f.port).map(f => port(p,f)));
    const used = referencedTextures(model);
    updated.textures = updated.textures.filter(t => used.has(t.id));
    return updated;
}

export function referencedTextures(model) {
    return new Set(model.parts.flatMap(p => p.faces.map(f => f.material.texture)));
}

export function packagePath(path) {
    return typeof path === 'string' && path.split('/').every(s =>
        /^[a-zA-Z0-9][a-zA-Z0-9_.-]*$/.test(s) && !s.endsWith('.') &&
        !/^(con|prn|aux|nul|com[1-9]|lpt[1-9])(?:\.|$)/i.test(s));
}

export function validate(model,catalog) {
    require(model?.format === 'darkcraft-block' && model.version === 1, 'Expected darkcraft-block version 1.');
    require(id(model.key) && label(model.name), 'Invalid block key or name.');
    require(model.basis && Object.keys(basis).every(k => model.basis[k] === basis[k]) &&
        equal(model.anchor,[0,0,0]), 'Invalid coordinate basis or anchor.');
    require(positive(model.size) && equal(model.authoredBounds,envelope(model.size)), 'Invalid authoring envelope.');
    require(Array.isArray(model.parts) && model.parts.length &&
        Array.isArray(model.textures) && Array.isArray(model.ports), 'A pack needs parts, textures and a port table.');
    require(model.preview === undefined || (packagePath(model.preview) && /\.png$/i.test(model.preview)),
        'Invalid preview path.');
    if (model.catalogRef !== undefined) {
        const ref = model.catalogRef;
        require(ref && ['blocks','items'].includes(ref.table) && Number.isSafeInteger(ref.id) &&
            catalog?.schema === 2 && catalog[ref.table]?.some(entry => entry.id === ref.id),
        'Invalid catalog reference or missing schema 2 catalog.');
    }
    const partIds = new Set(), faceIds = new Set(), portIds = new Set(), textureIds = new Set();
    const paths = new Set(model.preview ? [model.preview.toLowerCase()] : []);
    for (const texture of model.textures) {
        require(texture && unique(textureIds,texture.id), 'Invalid or duplicate texture ID.');
        require(packagePath(texture.path) && /\.png$/i.test(texture.path) &&
            !paths.has(texture.path.toLowerCase()), 'Invalid or duplicate texture path.');
        paths.add(texture.path.toLowerCase());
    }
    const ports = new Map();
    for (const part of model.parts) {
        require(part && unique(partIds,part.id) && label(part.name), 'Invalid or duplicate part ID or name.');
        validateTransform(part);
        require(Array.isArray(part.faces) && part.faces.length === 6, part.name + ' needs six faces.');
        const seen = new Set();
        for (const face of part.faces) {
            require(face && unique(faceIds,face.id) && sides.includes(face.side) &&
                !seen.has(face.side), 'Invalid or duplicate face on ' + part.name);
            seen.add(face.side);
            require(Array.isArray(face.tags) && face.tags.every(t => typeof t === 'string'),
                'Invalid tags on ' + face.id);
            const m = face.material;
            const rect = m?.rect;
            require(m && textureIds.has(m.texture) && vector(rect,4) &&
                rect.every(Number.isSafeInteger) && rect[0]>=0 && rect[1]>=0 &&
                rect[2]>0 && rect[3]>0 && rect[0]+rect[2]<=96 && rect[1]+rect[3]<=64 &&
                [0,90,180,270].includes(m.rotation) && typeof m.flipU === 'boolean' &&
                typeof m.flipV === 'boolean', 'Invalid texture or UV on ' + face.id);
            if (face.port !== undefined) {
                require(face.port && unique(portIds,face.port.id) &&
                    (face.port.name === null || label(face.port.name)), 'Invalid or duplicate port on ' + face.id);
                ports.set(face.port.id,port(part,face));
            }
        }
    }
    fit(model.parts,model.authoredBounds);
    const visual = bounds(model.parts);
    require(near(visual[1],0) && equal(model.visualBounds,visual), 'Geometry must be grounded and match visualBounds.');
    for (const actual of model.ports) {
        const expected = ports.get(actual?.id);
        require(expected && ['name','part','face','blockSide'].every(k => expected[k] === actual[k]) &&
            equal(actual.center,expected.center) && equal(actual.normal,expected.normal) &&
            JSON.stringify(actual.tags) === JSON.stringify(expected.tags), 'Invalid or duplicate port record.');
        ports.delete(actual.id);
    }
    require(!ports.size,'Missing port record.');
    return model;
}
