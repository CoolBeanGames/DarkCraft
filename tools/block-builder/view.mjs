import {add,sub,scale,dot,cross,unit,sideInfo,point,uv,envelope,rotate} from './model.mjs';

const triangles = [0,1,2,0,2,3];
const fov = Math.tan(Math.PI/7);

// Camera basis and clip-space projection adapted from Prefab Builder at 7095c5b.
const vertex = `
attribute vec3 position;
attribute vec2 uv;
uniform vec3 eye, right, up, forward;
uniform vec2 lens;
uniform float ortho, nearPlane, farPlane;
varying vec2 pixel;
void main() {
    vec3 p = position-eye;
    float depth = dot(forward,p);
    float w = mix(depth,1.0,ortho);
    float z = mix(depth*(1.0+2.0*nearPlane/farPlane)-2.0*nearPlane,2.0*depth/farPlane-1.0,ortho);
    gl_Position = vec4(dot(right,p)*lens.x,dot(up,p)*lens.y,z,w);
    pixel = uv;
}`;
const fragment = `
precision mediump float;
uniform sampler2D atlas;
uniform bool textured;
uniform vec4 color;
varying vec2 pixel;
void main() {
    vec4 texel = textured ? texture2D(atlas,pixel) : vec4(1.0);
    gl_FragColor = vec4(texel.rgb * texel.a + vec3(0.22) * (1.0-texel.a),1.0) * color;
}`;

function shader(gl,type,source) {
    const result = gl.createShader(type);
    gl.shaderSource(result,source);
    gl.compileShader(result);
    if (!gl.getShaderParameter(result,gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(result));
    return result;
}

export class View {
    constructor(canvas,overlay) {
        this.canvas = canvas;
        this.overlay = overlay;
        const gl = this.gl = canvas.getContext('webgl',{antialias:true,preserveDrawingBuffer:true});
        if (!gl) throw Error('WebGL is unavailable. Enable graphics acceleration.');
        const program = gl.createProgram();
        gl.attachShader(program,shader(gl,gl.VERTEX_SHADER,vertex));
        gl.attachShader(program,shader(gl,gl.FRAGMENT_SHADER,fragment));
        gl.linkProgram(program);
        if (!gl.getProgramParameter(program,gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program));
        gl.useProgram(program);
        this.uniform = Object.fromEntries(['eye','right','up','forward','lens','ortho','nearPlane','farPlane',
            'textured','color'].map(name => [name,gl.getUniformLocation(program,name)]));
        this.buffer = gl.createBuffer();
        this.attributes = ['position','uv'].map(name => gl.getAttribLocation(program,name));
        this.textures = new Map();
        this.mode = 'perspective';
        this.yaw = -.52;
        this.pitch = .42;
        this.zoom = 1;
        this.faces = [];
        gl.enable(gl.DEPTH_TEST);
        gl.enable(gl.CULL_FACE);
        gl.enable(gl.POLYGON_OFFSET_FILL);
        gl.polygonOffset(1,1);
    }

    setTextures(images) {
        const gl = this.gl;
        for (const [id,texture] of this.textures) {
            if (images.get(id) === texture.image) continue;
            gl.deleteTexture(texture.handle);
            this.textures.delete(id);
        }
        for (const [id,image] of images) {
            if (this.textures.has(id)) continue;
            const handle = gl.createTexture();
            gl.bindTexture(gl.TEXTURE_2D,handle);
            gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,gl.NEAREST);
            gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.NEAREST);
            gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);
            gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);
            gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,image);
            this.textures.set(id,{handle,image});
        }
    }

    setModel(model) {
        this.size = model.size;
        this.faces = model.parts.flatMap(part => part.faces.map(face => {
            const info = sideInfo[face.side];
            const corners = info.corners.map(c => point(part,c));
            const center = scale(add(corners[0],corners[2]),.5);
            const normal = rotate(part.orientation,info.normal);
            const vertices = triangles.flatMap(i => [...corners[i],...uv(face.material,info.uv[i])]);
            return {part,face,corners,center,normal,vertices,shade:info.shade};
        }));
    }

    camera() {
        const {width,height} = this.canvas;
        const ortho = this.mode !== 'perspective';
        const offset = this.mode === 'top' ? [0,1,0] : this.mode === 'front' ? [0,0,-1] :
            [Math.sin(this.yaw)*Math.cos(this.pitch),Math.sin(this.pitch),-Math.cos(this.yaw)*Math.cos(this.pitch)];
        const forward = scale(offset,-1);
        // Front presents +X to screen right, matching the authoring axes.
        const right = this.mode === 'top' ? [1,0,0] : unit(cross([0,1,0],forward));
        const up = cross(forward,right);
        const span = Math.hypot(...this.size);
        const framing = Math.max(1,height/width);
        const eye = add([0,this.size[1]/2,0],scale(offset,span*1.65*framing/(ortho ? 1 : this.zoom)));
        const lens = (ortho ? 1.7*this.zoom/(span*framing) : 1/fov);
        return {eye,right,up,forward,lens:[lens*height/width,lens],ortho,
            nearPlane:span*.005,farPlane:span*40*framing};
    }

    hit(nx,ny,camera = this.camera()) {
        const {eye,right,up,forward,lens,ortho} = camera;
        const offset = add(scale(right,nx/lens[0]),scale(up,ny/lens[1]));
        const origin = ortho ? add(eye,offset) : eye;
        const ray = ortho ? forward : unit(add(forward,offset));
        let hit = null, best = Infinity;
        for (const record of this.faces) {
            const facing = dot(ray,record.normal);
            if (facing >= -1e-10) continue;
            const t = dot(sub(record.center,origin),record.normal)/facing;
            if (t < 0 || t >= best) continue;
            const p = sub(add(origin,scale(ray,t)),record.corners[0]);
            const a = sub(record.corners[1],record.corners[0]);
            const b = sub(record.corners[3],record.corners[0]);
            const [u,v] = [dot(p,a)/dot(a,a),dot(p,b)/dot(b,b)];
            if (u>=0 && v>=0 && u<=1 && v<=1) {
                hit = record;
                best = t;
            }
        }
        return hit;
    }

    pick(event) {
        const r = this.canvas.getBoundingClientRect();
        return this.hit(2*(event.clientX-r.left)/r.width-1,1-2*(event.clientY-r.top)/r.height);
    }

    render(options = {}) {
        const {gl,canvas,uniform} = this;
        const ratio = Math.min(window.devicePixelRatio || 1,2);
        const w = Math.max(1,Math.round(canvas.clientWidth*ratio));
        const h = Math.max(1,Math.round(canvas.clientHeight*ratio));
        if (canvas.width !== w) canvas.width = w;
        if (canvas.height !== h) canvas.height = h;
        gl.viewport(0,0,w,h);
        gl.clearColor(.07,.092,.106,1);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
        const camera = this.camera();
        for (const name of ['eye','up','right','forward']) gl.uniform3fv(uniform[name],camera[name]);
        gl.uniform2fv(uniform.lens,camera.lens);
        gl.uniform1f(uniform.ortho,+camera.ortho);
        gl.uniform1f(uniform.nearPlane,camera.nearPlane);
        gl.uniform1f(uniform.farPlane,camera.farPlane);
        gl.bindBuffer(gl.ARRAY_BUFFER,this.buffer);
        for (const [i,attribute] of this.attributes.entries()) {
            gl.enableVertexAttribArray(attribute);
            gl.vertexAttribPointer(attribute,i === 0 ? 3 : 2,gl.FLOAT,false,20,i === 0 ? 0 : 12);
        }
        const draw = (mode,vertices,color,texture) => {
            if (!vertices.length) return;
            gl.uniform4fv(uniform.color,color);
            gl.uniform1i(uniform.textured,!!texture);
            if (texture) gl.bindTexture(gl.TEXTURE_2D,texture.handle);
            gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(vertices),gl.DYNAMIC_DRAW);
            gl.drawArrays(mode,0,vertices.length/5);
        };
        // The front-facing screen basis reverses projected triangle winding.
        gl.frontFace(gl.CW);
        for (const record of this.faces) {
            const shade = .6+.4*record.shade;
            draw(gl.TRIANGLES,record.vertices,[shade,shade,shade,1],this.textures.get(record.face.material.texture));
        }

        const line = (vertices,a,b) => vertices.push(...a,0,0,...b,0,0);
        const [x,,z,X,Y,Z] = envelope(this.size);
        const grid = [];
        for (let i=0;i<=10;i++) {
            const a = x+(X-x)*i/10, b = z+(Z-z)*i/10;
            line(grid,[a,-Y*.0001,z],[a,-Y*.0001,Z]);
            line(grid,[x,-Y*.0001,b],[X,-Y*.0001,b]);
        }
        draw(gl.LINES,grid,[.23,.33,.36,1]);
        if (options.bounds) {
            const edges = [];
            const at = i => [i&1 ? X : x,i&2 ? Y : 0,i&4 ? Z : z];
            for (let i=0;i<8;i++) for (const bit of [1,2,4])
                if (!(i&bit)) line(edges,at(i),at(i|bit));
            draw(gl.LINES,edges,[.29,.62,.64,1]);
        }
        const selected = this.faces.find(r => r.face.id === options.selected);
        if (selected) {
            const outline = [];
            const vertices = selected.corners.map(p => add(p,scale(selected.normal,Math.hypot(...this.size)*.0005)));
            for (let i=0;i<4;i++) line(outline,vertices[i],vertices[(i+1)%4]);
            draw(gl.LINES,outline,[1,.78,.4,1]);
        }
        this.overlay.replaceChildren();
        if (options.tags) for (const record of this.faces) {
            if (!record.face.tags.length && !record.face.port) continue;
            const delta = sub(record.center,camera.eye);
            const depth = camera.ortho ? 1 : dot(delta,camera.forward);
            const nx = dot(delta,camera.right)*camera.lens[0]/depth;
            const ny = dot(delta,camera.up)*camera.lens[1]/depth;
            if (Math.abs(nx) > 1 || Math.abs(ny) > 1 || this.hit(nx,ny,camera) !== record) continue;
            const marker = document.createElement('span');
            marker.className = record.face.port ? 'tag port' : 'tag';
            marker.style.left = (nx+1)*50+'%';
            marker.style.top = (1-ny)*50+'%';
            marker.textContent = [...(record.face.port ? [record.face.port.name || 'Port'] : []),...record.face.tags].join(' · ');
            this.overlay.append(marker);
        }
    }
}
