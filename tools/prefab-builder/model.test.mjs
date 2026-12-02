import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import {CATALOG_REVISION, catalogIndex, createPrefab, writeCell, serialize, deserialize, snapPrefab} from './model.mjs';
import {faceUV, makeGeometry, meshPrefab} from './mesh.mjs';
import {pickCell} from './view.mjs';

const read = path => JSON.parse(readFileSync(new URL(path, import.meta.url)));
const raw = read('../../assets/catalog/catalog.json');
const catalog = catalogIndex(raw);
const manifest = read('./geometry.json');
const geometry = makeGeometry(manifest);
const mesh = (...cells) => {
    const prefab = createPrefab();
    for (const [x, y, z, id] of cells) writeCell(prefab, [x,y,z], id);
    return meshPrefab(prefab, geometry);
};

test('all schema-2 catalog block atlases exist with canonical dimensions', () => {
    assert.equal(CATALOG_REVISION, manifest.renderReference);
    for (const block of raw.blocks) {
        const png = readFileSync(new URL('../../assets/catalog/' + block.texture, import.meta.url));
        assert.deepEqual([png.readUInt32BE(16), png.readUInt32BE(20)], [96,64]);
    }
});

test('cube has six faces and contiguous opaque cubes cull their shared faces', () => {
    assert.equal(mesh([0,0,0,1]).opaque.length / 12, 36);
    assert.equal(mesh([0,0,0,1], [1,0,0,1]).opaque.length / 12, 60);
});

test('timber face UVs resolve each panel and orient the front upright', () => {
    const {opaque} = mesh([0,0,0,4]);
    const expected = {front:[0,0], top:[1,0], back:[2,0], bottom:[0,1], left:[1,1], right:[2,1]};
    for (const [i, face] of geometry.faces.entries()) {
        assert.deepEqual(face.panel, expected[face.name]);
        const start = i * 72;
        assert.equal(opaque[start + 5], 4);
        assert.ok(Math.abs(opaque[start + 3] - faceUV(face, 0)[0]) < 1e-7);
        assert.ok(Math.abs(opaque[start + 4] - faceUV(face, 0)[1]) < 1e-7);
    }
    const front = geometry.faces.find(face => face.name === 'front');
    assert.deepEqual(front.corners[0], [0,0,0]);
    assert.deepEqual(front.corners[1], [0,1,0]);
    assert.ok(faceUV(front, 0)[1] > faceUV(front, 1)[1]);
});

test('stairs have two treads, and fences extend only toward solid neighbors', () => {
    const {opaque} = mesh([0,0,0,24]);
    assert.equal(opaque.length / 12, 66);
    const frontHalf = [];
    for (let i = 0; i < opaque.length; i += 12) {
        if (opaque[i + 2] < .5) frontHalf.push(opaque[i + 1]);
    }
    assert.equal(Math.max(...frontHalf), .5);
    const post = mesh([0,0,0,39]).opaque.length;
    const ladder = mesh([1,0,0,23]).opaque.length;
    assert.equal(ladder, 6 * 36 * 12);
    assert.equal(mesh([0,0,0,39], [1,0,0,23]).opaque.length, post + ladder);
    assert.ok(mesh([0,0,0,39], [1,0,0,1]).opaque.length > post + 36 * 12);
});

test('glass is emitted separately with alpha; stacked liquid uses full height', () => {
    const glass = mesh([0,0,0,42], [1,0,0,42]);
    assert.equal(glass.opaque.length, 0);
    assert.equal(glass.transparent.length, 12);
    assert.equal(glass.transparent[0].vertices[9], .25);
    const water = mesh([0,0,0,58], [0,1,0,58]);
    assert.equal(water.transparent.length, 10);
    assert.ok(water.transparent.some(face => face.center[1] === .5));
    assert.ok(water.transparent.some(face => face.center[1] === 1.1));
});

test('signed coordinates and exact block and item IDs survive round trip', () => {
    const prefab = createPrefab('Dungeon');
    writeCell(prefab, [-3,1,4], 18);
    writeCell(prefab, [0,0,0], 90);
    const item = raw.items.find(row => row.material_id === 0);
    prefab.chests.set('-3,1,4', {at:[-3,1,4], allow:[1,item.id], deny:[item.id]});
    prefab.sockets.push({name:'exit', at:[3,1,4], facing:'east'});
    const data = serialize(prefab);
    assert.deepEqual(serialize(deserialize(JSON.parse(JSON.stringify(data)), catalog)), data);
    assert.throws(() => deserialize({...data, blocks: [...data.blocks, [1,1,1,0]]}, catalog), /air/);
    writeCell(prefab, [-3,1,4], 0);
    assert.equal(prefab.chests.size, 0);
});

test('paired sockets translate cells and metadata, and collision leaves target untouched', () => {
    const hall = createPrefab('Hall'), room = createPrefab('Room');
    hall.sockets.push({name:'join', at:[2,1,0], facing:'east'});
    room.sockets.push({name:'join', at:[0,1,0], facing:'west'}, {name:'rear', at:[4,1,0], facing:'east'});
    writeCell(room, [1,1,0], 18);
    room.chests.set('1,1,0', {at:[1,1,0], allow:[2], deny:[]});
    writeCell(hall, [4,1,0], 4);
    const old = serialize(hall);
    assert.throws(() => snapPrefab(hall, room, 'join', 'join'), /overlap/);
    assert.deepEqual(serialize(hall), old);
    writeCell(hall, [4,1,0], 0);
    snapPrefab(hall, room, 'join', 'join');
    assert.deepEqual(hall.cells.get('4,1,0'), [4,1,0,18]);
    assert.deepEqual(hall.chests.get('4,1,0').at, [4,1,0]);
    assert.deepEqual(hall.sockets, [{name:'rear', at:[7,1,0], facing:'east'}]);
});

test('3D pick finds a block and the visible adjacent cell; slice picks the selected Y', () => {
    const prefab = createPrefab();
    writeCell(prefab, [-2,0,0], 42);
    assert.deepEqual(pickCell([-1.5,2.5,.5], [0,-1,0], prefab.cells, 0),
        {hit:[-2,0,0], place:[-2,1,0]});
    assert.deepEqual(pickCell([-1.5,2.5,.5], [0,-1,0], prefab.cells, -1, true),
        {hit:null, place:[-2,-1,0]});
});
