import {add, sub, key, DIRECTIONS, LIMIT, validCell} from './model.mjs';
import {meshPrefab} from './mesh.mjs';

const scale = (a, s) => a.map(n => n * s);
const dot = (a, b) => a.reduce((sum, n, i) => sum + n * b[i], 0);
const cross = ([x,y,z], [a,b,c]) => [y*c-z*b, z*a-x*c, x*b-y*a];
const normalize = a => scale(a, 1 / Math.hypot(...a));
const FOV = Math.tan(Math.PI / 7);

export function pickCell(origin, ray, cells, layer, sliceOnly = false) {
    const plane = layer + (ray[1] > 0 ? 1 : 0);
    const ground = (plane - origin[1]) / ray[1];
    const floorCell = ground >= 0 && Number.isFinite(ground)
        ? add(origin, scale(ray, ground)).map((n, i) => i === 1 ? layer : Math.floor(n)) : null;
    if (!sliceOnly) {
        const xyz = origin.map(Math.floor);
        const step = ray.map(Math.sign);
        const delta = ray.map(n => n ? Math.abs(1 / n) : Infinity);
        const next = xyz.map((n, i) => ray[i] ? (n + (step[i] > 0 ? 1 : 0) - origin[i]) / ray[i] : Infinity);
        let adjacent = null;
        for (let i = 0; i < LIMIT * 12; i++) {
            if (cells.has(key(xyz))) return {hit: xyz, place: adjacent ?? floorCell};
            const axis = next.indexOf(Math.min(...next));
            if (next[axis] > LIMIT * 6) break;
            adjacent = xyz.slice();
            xyz[axis] += step[axis];
            next[axis] += delta[axis];
        }
    }
    return {hit: floorCell && cells.has(key(floorCell)) ? floorCell : null, place: floorCell};
}

const vertexSource = `
attribute vec3 position;
attribute vec2 uv;
attribute float material;
attribute vec4 color;
attribute vec2 flatOffset;
uniform vec3 eye, right, up, forward;
uniform vec2 lens;
uniform vec2 tiles;
varying vec2 pixel;
varying vec4 tint;
varying float flatColor;
void main() {
    vec3 axis = right;
    if (flatOffset.x > 0.5 && abs(flatOffset.y) > 0.0) {
        vec2 toward = eye.xz - position.xz;
        if (length(toward) > 0.001) axis = normalize(vec3(toward.y, 0.0, -toward.x));
    }
    vec3 p = position + axis * flatOffset.y - eye;
    float depth = dot(forward, p);
    gl_Position = vec4(dot(right, p) * lens.x, dot(up, p) * lens.y,
        depth * 1.0002 - 0.079, depth);
    vec2 tile = vec2(mod(material, tiles.x), floor(material / tiles.x));
    pixel = (tile + uv) / tiles;
    tint = color;
    flatColor = flatOffset.x;
}`;
const fragmentSource = `
precision mediump float;
uniform sampler2D atlas;
varying vec2 pixel;
varying vec4 tint;
varying float flatColor;
void main() {
    gl_FragColor = flatColor > 0.5 ? tint : texture2D(atlas, pixel) * tint;
}`;

function shader(gl, type, source) {
    const result = gl.createShader(type);
    gl.shaderSource(result, source);
    gl.compileShader(result);
    if (!gl.getShaderParameter(result, gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(result));
    return result;
}

const pixelImage = url => new Promise((resolve, reject) => {
    const img = new Image();
    img.onload = () => img.width === 96 && img.height === 64 ? resolve(img) : reject(Error('Invalid atlas: ' + url));
    img.onerror = () => reject(Error('Missing atlas: ' + url));
    img.src = url;
});

function linesAt(cell, color, size = [1, 1, 1]) {
    const vertices = [];
    function point(coords) {
        vertices.push(...add(cell, coords.map((v,i) => v * size[i])), 0,0,0, ...color,1,0);
    }
    for (let i = 0; i < 8; i++) {
        for (let axis = 0; axis < 3; axis++) {
            const bit = 1 << axis;
            if (i & bit) continue;
            for (const corner of [i, i | bit]) point([corner & 1, (corner >> 1) & 1, corner >> 2]);
        }
    }
    return vertices;
}

export class View {
    constructor(canvas) {
        this.canvas = canvas;
        const gl = this.gl = canvas.getContext('webgl', {antialias: true, preserveDrawingBuffer: true});
        if (!gl) throw Error('WebGL is unavailable. Enable hardware acceleration in your browser.');
        const program = gl.createProgram();
        gl.attachShader(program, shader(gl, gl.VERTEX_SHADER, vertexSource));
        gl.attachShader(program, shader(gl, gl.FRAGMENT_SHADER, fragmentSource));
        gl.linkProgram(program);
        if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program));
        gl.useProgram(program);
        this.uniforms = Object.fromEntries(['eye', 'up', 'right', 'forward', 'lens', 'tiles']
            .map(name => [name, gl.getUniformLocation(program, name)]));
        this.attributes = ['position', 'uv', 'material', 'color', 'flatOffset']
            .map(name => gl.getAttribLocation(program, name));
        this.buffers = Array.from({length: 3}, () => gl.createBuffer());
        this.target = [0, 1, 0];
        this.yaw = .72;
        this.pitch = .54;
        this.distance = 15;
        this.opaqueCount = 0;
        this.transparent = [];
        gl.enable(gl.DEPTH_TEST);
        gl.enable(gl.CULL_FACE);
        gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
    }

    async textures(blocks) {
        const gl = this.gl;
        const maxId = Math.max(...blocks.keys());
        const columns = Math.min(12, Math.floor(gl.getParameter(gl.MAX_TEXTURE_SIZE) / 96));
        const rows = Math.ceil((maxId + 1) / columns);
        const atlas = document.createElement('canvas');
        atlas.width = columns * 96;
        atlas.height = rows * 64;
        if (atlas.height > gl.getParameter(gl.MAX_TEXTURE_SIZE)) throw Error('Block atlas exceeds GPU limits.');
        const ctx = atlas.getContext('2d');
        await Promise.all([...blocks.values()].map(async block => {
            const img = await pixelImage('/catalog/' + block.texture);
            ctx.drawImage(img, block.id % columns * 96, Math.floor(block.id / columns) * 64);
        }));
        gl.bindTexture(gl.TEXTURE_2D, gl.createTexture());
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, atlas);
        gl.uniform2f(this.uniforms.tiles, columns, rows);
    }

    basis() {
        const offset = [Math.sin(this.yaw) * Math.cos(this.pitch), Math.sin(this.pitch),
            Math.cos(this.yaw) * Math.cos(this.pitch)];
        const forward = scale(offset, -1);
        const right = normalize(cross(forward, [0, 1, 0]));
        return {eye: add(this.target, scale(offset, this.distance)), forward, right, up: cross(right, forward)};
    }

    pick(event, cells, layer, slice) {
        const rect = this.canvas.getBoundingClientRect();
        const {eye, forward, right, up} = this.basis();
        const dx = 2 * (event.clientX - rect.left) / rect.width - 1;
        const dy = 1 - 2 * (event.clientY - rect.top) / rect.height;
        const ray = normalize(add(add(forward, scale(right, dx * FOV * rect.width / rect.height)),
            scale(up, dy * FOV)));
        return pickCell(eye, ray, cells, layer, slice);
    }

    frame(cells) {
        if (!cells.size) { this.target = [0,1,0]; this.distance = 15; return; }
        const min = [Infinity,Infinity,Infinity], max = [-Infinity,-Infinity,-Infinity];
        for (const row of cells.values()) {
            for (let i = 0; i < 3; i++) {
                min[i] = Math.min(min[i], row[i]);
                max[i] = Math.max(max[i], row[i] + 1);
            }
        }
        this.target = scale(add(min, max), .5);
        this.distance = Math.max(4, Math.min(720, Math.hypot(...sub(max, min)) * 1.55));
    }

    setMesh(prefab, geometry) {
        const mesh = meshPrefab(prefab, geometry);
        const gl = this.gl;
        this.bind(0);
        gl.bufferData(gl.ARRAY_BUFFER, mesh.opaque, gl.STATIC_DRAW);
        this.opaqueCount = mesh.opaque.length / 12;
        this.transparent = mesh.transparent;
        this.transparentView = null;
    }

    bind(index) {
        const gl = this.gl;
        gl.bindBuffer(gl.ARRAY_BUFFER, this.buffers[index]);
        let offset = 0;
        for (const [i, size] of [3,2,1,4,2].entries()) {
            const attribute = this.attributes[i];
            gl.enableVertexAttribArray(attribute);
            gl.vertexAttribPointer(attribute, size, gl.FLOAT, false, 48, offset);
            offset += size * 4;
        }
    }

    draw(layer, hover, sockets) {
        const gl = this.gl;
        const ratio = Math.min(2, window.devicePixelRatio || 1);
        const w = Math.max(1, Math.round(this.canvas.clientWidth * ratio));
        const h = Math.max(1, Math.round(this.canvas.clientHeight * ratio));
        if (this.canvas.width !== w) this.canvas.width = w;
        if (this.canvas.height !== h) this.canvas.height = h;
        gl.viewport(0, 0, w, h);
        gl.clearColor(.096, .112, .135, 1);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
        const camera = this.basis();
        const {eye, forward} = camera;
        for (const [name, value] of Object.entries(camera)) gl.uniform3fv(this.uniforms[name], value);
        gl.uniform2f(this.uniforms.lens, h / (w * FOV), 1 / FOV);
        this.bind(0);
        gl.drawArrays(gl.TRIANGLES, 0, this.opaqueCount);

        const lines = [], mid = this.target.map(Math.round), span = Math.min(256, Math.max(12, Math.ceil(this.distance)));
        function point(x, y, z, color) {
            lines.push(x,y,z, 0,0,0, ...color,1, 1,0);
        }
        const y = layer - .002;
        for (let i = -span; i <= span; i++) {
            const x = mid[0] + i, z = mid[2] + i;
            const minor = [.18,.21,.25], major = [.25,.30,.35];
            for (const [a, b] of [[x, mid[2] - span], [x, mid[2] + span]])
                point(a,y,b,x === 0 ? [.25,.44,.61] : x % 5 ? minor : major);
            for (const [a, b] of [[mid[0] - span, z], [mid[0] + span, z]])
                point(a,y,b,z === 0 ? [.56,.32,.28] : z % 5 ? minor : major);
        }
        for (const socket of sockets) {
            lines.push(...linesAt(add(socket.at, [.2,.2,.2]), [.27,.86,.94,1], [.6,.6,.6]));
            const center = add(socket.at, [.5,.5,.5]);
            const normal = DIRECTIONS[socket.facing];
            const side = normal[0] ? [0,0,1] : [1,0,0];
            const tip = add(center, scale(normal, .78));
            const shoulder = add(center, scale(normal, .54));
            const cyan = [.27,.86,.94];
            for (const from of [center, add(shoulder, scale(side, .12)), add(shoulder, scale(side, -.12))]) {
                point(...from, cyan);
                point(...tip, cyan);
            }
        }
        if (hover?.at && validCell(hover.at))
            lines.push(...linesAt(add(hover.at, [-.002,-.002,-.002]), hover.color, [1.004,1.004,1.004]));
        this.bind(2);
        gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(lines), gl.DYNAMIC_DRAW);
        gl.drawArrays(gl.LINES, 0, lines.length / 12);

        if (this.transparent.length) {
            this.bind(1);
            const cameraKey = forward.join(',');
            if (cameraKey !== this.transparentView) {
                const sorted = this.transparent.map(face => ({...face, depth: dot(face.center, forward)}));
                sorted.sort((a, b) => b.depth - a.depth);
                const vertices = new Float32Array(sorted.length * 72);
                for (const [i, face] of sorted.entries()) vertices.set(face.vertices, i * 72);
                gl.bufferData(gl.ARRAY_BUFFER, vertices, gl.DYNAMIC_DRAW);
                this.transparentView = cameraKey;
            }
            gl.enable(gl.BLEND);
            gl.depthMask(false);
            gl.drawArrays(gl.TRIANGLES, 0, this.transparent.length * 6);
            gl.depthMask(true);
            gl.disable(gl.BLEND);
        }
    }
}
