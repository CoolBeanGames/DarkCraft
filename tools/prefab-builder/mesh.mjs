import {add, key} from './model.mjs';

const TRIANGLES = [0, 1, 2, 0, 2, 3];

export function makeGeometry(manifest) {
    if (manifest.schema !== 1 || manifest.catalogSchema !== 2 || manifest.faces.length !== 6)
        throw Error('Unsupported geometry manifest.');
    return {
        faces: manifest.faces.map(face => ({...face, coordinates: TRIANGLES.map(i => faceUV(face, i))})),
        spec: id => ({...manifest.defaultBlock, ...manifest.blocks[id]}),
        overrides: new Map(Object.entries(manifest.blocks).map(([id, shape]) => [
            Number(id), {...manifest.defaultBlock, ...shape},
        ])),
        fallback: manifest.defaultBlock,
        nonOccludingSolids: new Set(manifest.nonOccludingSolids),
    };
}

export function faceUV(face, corner) {
    const [u, v] = face.uv[corner];
    return [(face.panel[0] * 32 + .5 + u * 31) / 96,
        (face.panel[1] * 32 + .5 + v * 31) / 64];
}

export function meshPrefab(prefab, geometry) {
    const opaque = [], transparent = [];
    const {faces, fallback, overrides, nonOccludingSolids} = geometry;
    const shape = id => overrides.get(id) ?? fallback;
    const at = xyz => prefab.cells.get(key(xyz))?.[3] ?? 0;
    const height = (xyz, spec) => shape(at(add(xyz, [0, 1, 0]))).kind === 'liquid' ? 1 : spec.height;

    for (const [x, y, z, id] of prefab.cells.values()) {
        const xyz = [x, y, z], spec = shape(id);
        if (spec.kind === 'billboard') {
            for (const blade of spec.bladeIndices) {
                const dx = blade * spec.spacing;
                const coords = [[dx + spec.base[0], 0], [dx + spec.base[1], 0],
                    [dx * spec.tipScale, spec.height - Math.abs(blade) * spec.heightStep]];
                for (const [offset, dy] of coords)
                    opaque.push(x + .5, y + dy, z + .5, 0, 0, id, ...spec.color, 1, 1, offset);
                for (const [offset, dy] of [...coords].reverse())
                    opaque.push(x + .5, y + dy, z + .5, 0, 0, id, ...spec.color, 1, 1, offset);
            }
            continue;
        }
        const neighbors = faces.map(face => add(xyz, face.normal));
        const neighborIds = neighbors.map(at);
        const boxes = [...spec.boxes];
        if (spec.kind === 'fence') {
            for (const [i, face] of faces.entries()) {
                if (face.normal[1] || !shape(neighborIds[i]).solid) continue;
                const axis = face.normal[0] ? 0 : 2;
                for (const h of spec.railHeights) {
                    const a = .5 - spec.railHalfWidth, b = .5 + spec.railHalfWidth;
                    const rail = [a, h, a, b, h + spec.railHeight, b];
                    if (face.normal[axis] < 0) rail[axis] = 0;
                    else rail[axis + 3] = 1;
                    boxes.push(rail);
                }
            }
        }
        const liquid = spec.kind === 'liquid';
        const surface = liquid ? height(xyz, spec) : 0;
        for (const [i, face] of faces.entries()) {
            const otherId = neighborIds[i], other = shape(otherId);
            const adjacentLiquid = liquid && other.kind === 'liquid';
            const side = face.normal[1] === 0;
            const occludes = other.solid && !nonOccludingSolids.has(otherId);
            if (occludes && (liquid ? face.name !== 'top' || surface === 1 : spec.boxes === fallback.boxes)) continue;
            if (adjacentLiquid && !side) continue;
            const lower = adjacentLiquid ? height(neighbors[i], other) : 0;
            if (liquid && side && lower >= surface) continue;

            const [r, g, b] = spec.tint ?? [1, 1, 1];
            const shade = face.shade;
            for (const [part, bounds] of boxes.entries()) {
                if (spec.kind === 'stairs' && face.name === 'bottom' && part === 1) continue;
                let box = bounds;
                if (spec.kind === 'stairs' && face.name === 'top' && part === 0)
                    box = [...bounds.slice(0, 5), .5];
                if (liquid) box = [0, side ? lower : 0, 0, 1, surface, 1];

                const vertices = spec.alpha === 1 ? opaque : [];
                for (let vertex = 0; vertex < 6; vertex++) {
                    const [cx, cy, cz] = face.corners[TRIANGLES[vertex]];
                    const [u, v] = face.coordinates[vertex];
                    vertices.push(x + box[3 * cx], y + box[1 + 3 * cy], z + box[2 + 3 * cz],
                        u, v, id, r * shade, g * shade, b * shade, spec.alpha, 0, 0);
                }
                if (spec.alpha !== 1) {
                    const center = face.corners[0].map((n, axis) =>
                        xyz[axis] + (box[axis + 3 * n] + box[axis + 3 * face.corners[2][axis]]) / 2);
                    transparent.push({center, vertices});
                }
            }
        }
    }
    return {opaque: new Float32Array(opaque), transparent};
}
