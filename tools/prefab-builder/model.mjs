export const AIR = 0;
export const CHEST = 18;
export const CATALOG_REVISION = '9411a33';
export const LIMIT = 128;
export const DIRECTIONS = {
    east: [1, 0, 0], west: [-1, 0, 0], up: [0, 1, 0],
    down: [0, -1, 0], south: [0, 0, 1], north: [0, 0, -1],
};
export const add = (a, b) => a.map((n, i) => n + b[i]);
export const sub = (a, b) => a.map((n, i) => n - b[i]);
export const key = xyz => xyz.join(',');
export const validCell = xyz => Array.isArray(xyz) && xyz.length === 3 &&
    xyz.every(n => Number.isInteger(n) && n >= -LIMIT && n < LIMIT);
const compare = (a, b) => a[0] - b[0] || a[1] - b[1] || a[2] - b[2];

export function createPrefab(name = 'Untitled prefab') {
    return {name, cells: new Map(), chests: new Map(), sockets: []};
}

export function writeCell(prefab, xyz, id) {
    if (!validCell(xyz)) throw Error('Cell is outside the editing range.');
    const k = key(xyz);
    if (id === AIR) prefab.cells.delete(k);
    else prefab.cells.set(k, [...xyz, id]);
    if (id !== CHEST) prefab.chests.delete(k);
}

export function catalogIndex(catalog) {
    if (catalog.schema !== 2 || catalog.face_size !== 32 ||
        catalog.texture_width !== 96 || catalog.texture_height !== 64)
        throw Error('Expected DarkCraft catalog schema 2 with 96 × 64 textures.');
    return {
        blocks: new Map(catalog.blocks.map(block => [block.id, block])),
        items: new Map(catalog.items.map(item => [item.id, item])),
    };
}

export function serialize(prefab) {
    return {
        format: 'darkcraft-prefab', version: 1, catalogSchema: 2, catalogRevision: CATALOG_REVISION, geometrySchema: 1,
        name: prefab.name,
        axes: {x: 'east', y: 'up', z: 'south'},
        blocks: [...prefab.cells.values()].sort(compare),
        chests: [...prefab.chests.values()].sort((a, b) => compare(a.at, b.at)),
        sockets: prefab.sockets,
    };
}

export function deserialize(data, catalog) {
    if (data?.format !== 'darkcraft-prefab' || data.version !== 1 ||
        data.catalogSchema !== 2 || data.geometrySchema !== 1)
        throw Error('Unsupported prefab format or schema version.');
    if (typeof data.name !== 'string' || !data.name.trim() || data.name.length > 120 ||
        !['blocks', 'chests', 'sockets'].every(k => Array.isArray(data[k])))
        throw Error('Invalid prefab header.');
    const prefab = createPrefab(data.name);
    for (const row of data.blocks) {
        if (!Array.isArray(row) || row.length !== 4) throw Error('Expected [x, y, z, blockId].');
        const [x, y, z, id] = row;
        const xyz = [x, y, z];
        if (!catalog.blocks.has(id) || id === AIR || prefab.cells.has(key(xyz)))
            throw Error('Unknown block ID, explicit air, or duplicate cell.');
        writeCell(prefab, xyz, id);
    }
    for (const rule of data.chests) {
        const {at, allow, deny} = rule;
        if (!validCell(at) || prefab.cells.get(key(at))?.[3] !== CHEST || prefab.chests.has(key(at)))
            throw Error('Chest rule must reference a unique placed chest.');
        for (const list of [allow, deny]) {
            if (!Array.isArray(list) || !list.every(id => catalog.items.has(id)) ||
                new Set(list).size !== list.length) throw Error('Invalid or duplicate chest item ID.');
        }
        prefab.chests.set(key(at), {at, allow, deny});
    }
    const names = new Set();
    for (const socket of data.sockets) {
        const {name, at, facing} = socket;
        if (typeof name !== 'string' || !name.trim() || name.length > 80 || names.has(name) ||
            !validCell(at) || !Object.hasOwn(DIRECTIONS, facing)) throw Error('Invalid or duplicate socket.');
        prefab.sockets.push({name, at, facing});
        names.add(name);
    }
    return prefab;
}

export function snapPrefab(target, source, targetName, sourceName) {
    const a = target.sockets.find(socket => socket.name === targetName);
    const b = source.sockets.find(socket => socket.name === sourceName);
    if (!a || !b) throw Error('Select a socket on each room.');
    const outward = DIRECTIONS[a.facing];
    if (key(add(outward, DIRECTIONS[b.facing])) !== '0,0,0')
        throw Error('Socket faces must oppose each other.');
    const offset = sub(add(a.at, outward), b.at);
    const cells = [...source.cells.values()].map(([x, y, z, id]) => [...add([x, y, z], offset), id]);
    if (cells.some(row => !validCell(row.slice(0, 3)) || target.cells.has(key(row.slice(0, 3)))))
        throw Error('Snap would overlap a block or exceed the editing range.');
    const names = new Set(target.sockets.filter(socket => socket !== a).map(socket => socket.name));
    const sockets = source.sockets.filter(socket => socket !== b).map(socket => {
        const at = add(socket.at, offset);
        if (!validCell(at)) throw Error('Snap would move a socket outside the editing range.');
        let name = socket.name;
        for (let n = 2; names.has(name); n++) {
            const suffix = ' (' + n + ')';
            name = socket.name.slice(0, 80 - suffix.length) + suffix;
        }
        names.add(name);
        return {...socket, name, at};
    });
    for (const [x, y, z, id] of cells) writeCell(target, [x, y, z], id);
    for (const rule of source.chests.values()) {
        const at = add(rule.at, offset);
        target.chests.set(key(at), {...rule, at});
    }
    target.sockets = target.sockets.filter(socket => socket !== a).concat(sockets);
}
