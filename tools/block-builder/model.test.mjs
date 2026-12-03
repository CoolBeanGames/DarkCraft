import assert from 'node:assert/strict';
import {test} from 'node:test';
import {readFile,mkdtemp,writeFile,mkdir,rm} from 'node:fs/promises';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {bounds,copyPart,corners,createModel,createPart,euler,manifest,point,
    portId,quaternion,rotate,settle,sideInfo,uv,validate} from './model.mjs';
import {inspectFiles,packFiles,unzip,zip} from './package.mjs';
import {validatePack} from './validate.mjs';

const identity = () => {
    const model = createModel('fixture','Fixture',[1,1,1]);
    model.textures.push({id:'color',path:'textures/color.png'});
    model.parts.push(createPart('foot','Foot',[.4,.2,.4],'color'));
    return model;
};
const fixture = name => new URL('samples/'+name,import.meta.url);
const close = (a,b) => assert.ok(a.every((v,i) => Math.abs(v-b[i])<1e-8),a+' != '+b);

test('translate, rotate and scale settle the assembly by the same displacement', () => {
    const model = identity();
    const foot = model.parts[0], shelf = createPart('shelf','Shelf',[.45,.08,.3],'color');
    shelf.translation[1] = .55;
    model.parts.push(shelf);
    for (const edit of [
        () => {foot.translation[1] -= .16;},
        () => {foot.scale[1] = 1.4;},
        () => {foot.orientation = quaternion([20,5,17]);}
    ]) {
        edit();
        const gap = shelf.translation[1]-foot.translation[1];
        settle(model);
        close([bounds(model.parts)[1],shelf.translation[1]-foot.translation[1]],[0,gap]);
        validate(manifest(model));
    }
});

test('rotated corners, horizontal translation and smaller envelopes reject impossible edits', () => {
    const model = identity(), foot = model.parts[0];
    foot.dimensions = [.8,.2,.8];
    foot.orientation = quaternion([0,45,0]);
    assert.throws(() => settle(structuredClone(model)),/Foot.*exceeds/);
    foot.orientation = [0,0,0,1];
    foot.translation[2] = -.2;
    assert.throws(() => settle(structuredClone(model)),/Foot.*exceeds/);
    foot.translation[2] = 0;
    model.size[0] = .7;
    assert.throws(() => settle(structuredClone(model)),/Foot.*exceeds/);
    model.size = [1,.1,1];
    assert.throws(() => settle(structuredClone(model)),/Foot.*exceeds/);
});

test('quaternion Euler controls and mirrored transforms preserve asymmetric cuboids', () => {
    const model = identity(), foot = model.parts[0];
    foot.center = [.1,.07,.13];
    foot.translation = [.17,.33,-.2];
    foot.scale = [.7,1.2,.61];
    for (const angles of [[-12,25,50],[18,90,-36],[42,-90,26],[172,-117,4]]) {
        foot.orientation = quaternion(angles);
        const q = quaternion(euler(foot.orientation));
        close(rotate(q,[1,2,3]),rotate(foot.orientation,[1,2,3]));
    }
    const mirror = copyPart(foot,'mirror',true);
    const reflect = ([x,y,z]) => [-x,y,z];
    for (const p of corners(foot))
        assert.ok(corners(mirror).some(q => q.every((v,i) => Math.abs(v-reflect(p)[i])<1e-8)));
    const originalFace = foot.faces.find(f => f.side==='right');
    const mirroredFace = mirror.faces.find(f => f.side==='left');
    assert.deepEqual(mirroredFace.material.rect,originalFace.material.rect);
    assert.equal(mirroredFace.material.flipU,true);
});

test('asymmetric rectangles use top-left texel centers and clockwise rotation', () => {
    const material = {rect:[10,20,11,17],rotation:90,flipU:false,flipV:false};
    const pixels = (m,c) => uv(m,c).map((v,i) => v*[96,64][i]);
    close(pixels(material,[0,0]),[10.5,36.5]);
    close(pixels(material,[1,0]),[10.5,20.5]);
    close(pixels({...material,flipU:true,flipV:true},[0,0]),[20.5,20.5]);
});

test('decorative tags and rotated outward ports survive a ZIP round trip', async () => {
    const model = identity(), part = model.parts[0];
    const face = part.faces[0];
    face.tags = [' port:input ','舗装','label\nexact','connect:pipe'];
    face.port = {id:portId(face),name:null};
    part.orientation = quaternion([0,40,0]);
    settle(model);
    const bytes = await readFile(fixture('six-face-cube/textures/atlas.png'));
    const files = packFiles(model,new Map([['color',bytes]]));
    const reopened = inspectFiles(unzip(new Uint8Array(await zip(files).arrayBuffer())));
    assert.deepEqual(reopened.model.parts[0].faces[0].tags,face.tags);
    const port = reopened.model.ports[0];
    assert.deepEqual(port.tags,face.tags);
    assert.equal(port.blockSide,undefined);
    close(port.normal,rotate(part.orientation,sideInfo.front.normal));
    close(port.center,point(part,[.5,.5,0]));
});

test('validator rejects ID collisions, invalid values, stale metadata and unsafe paths', () => {
    const model = identity();
    const fail = (edit,error) => {
        const data = manifest(model);
        edit(data);
        assert.throws(() => validate(data),error);
    };
    fail(m => m.parts.push(m.parts[0]),/duplicate part/);
    fail(m => m.parts[0].faces[1].id = m.parts[0].faces[0].id,/duplicate face/);
    fail(m => m.parts[0].orientation = [0,0,0,.8],/Invalid transform/);
    fail(m => m.parts[0].scale[1] = Infinity,/Invalid transform/);
    fail(m => m.parts[0].faces[0].material.rect = [90,0,8,8],/Invalid texture or UV/);
    fail(m => m.textures[0].path = '../escape.png',/texture path/);
    fail(m => m.textures[0].path = 'textures\\escape.png',/texture path/);
    fail(m => m.parts[0].translation[1] += .1,/grounded/);
    fail(m => m.catalogRef = {table:'items',id:5},/catalog reference/);
    const good = manifest(model);
    good.catalogRef = {table:'items',id:5};
    const catalog = {schema:2,items:[{id:5}],blocks:[{id:7}]};
    validate(good,catalog);
    good.catalogRef.table = 'blocks';
    assert.throws(() => validate(good,catalog),/catalog reference/);
});

test('sample folders validate and import with only package files', async () => {
    const clean = await mkdtemp(join(tmpdir(),'darkcraft-block-'));
    try {
        for (const key of ['six-face-cube','rotated-shelf','port-machine']) {
            const original = await validatePack(fixture(key));
            const files = packFiles(original.model,original.textures);
            const dir = join(clean,key);
            await mkdir(join(dir,'textures'),{recursive:true});
            for (const [name,data] of files) await writeFile(join(dir,name),data);
            const reimported = await validatePack(dir);
            assert.deepEqual(reimported,original);
            const archive = join(clean,key+'.zip');
            await writeFile(archive,Buffer.from(await zip(files).arrayBuffer()));
            assert.deepEqual(await validatePack(archive),original);
            files.delete('textures/atlas.png');
            assert.throws(() => inspectFiles(files),/Missing textures/);
        }
        const machine = (await validatePack(fixture('port-machine'))).model;
        assert.deepEqual(Object.fromEntries(machine.ports.map(p => [p.name,p.blockSide])),
            {input:'top',fuel:'back',output:'bottom'});
    } finally {
        await rm(clean,{recursive:true});
    }
});
