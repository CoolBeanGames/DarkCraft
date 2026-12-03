import {createModel,createPart,copyPart,settle,manifest,sides,tile,portId,
    euler,quaternion,validate} from './model.mjs';
import {imageFrom,inspectFiles,packFiles,zip,unzip} from './package.mjs';
import {View} from './view.mjs';

const $ = id => document.getElementById(id);
const canvas = $('scene');
const examples = [['six-face-cube','Six-face cube'],['rotated-shelf','Rotated shelf'],['port-machine','Port machine']];
let catalog, model, view, partId, localSide = 'front';
let serial = 0;
let textures = new Map(), images = new Map();
const originalTags = new WeakMap();

function status(message,error = false) {
    $('status').textContent = message;
    $('status').classList.toggle('error',error);
}

function action(fn) {
    return async event => {
        event?.preventDefault();
        try { await fn(event); }
        catch (error) { status(error.message,true); }
    };
}

function fields(container,labels,title) {
    const row = document.createElement('div');
    row.className = 'axis';
    if (title) {
        const heading = document.createElement('div');
        heading.className = 'field-title';
        heading.textContent = title;
        row.append(heading);
    }
    const inputs = labels.map(text => {
        const label = document.createElement('label');
        const input = document.createElement('input');
        label.textContent = text;
        input.type = 'number';
        input.step = 'any';
        input.required = true;
        input.setAttribute('aria-label',title ? title+' '+text : text);
        label.append(input);
        row.append(label);
        return input;
    });
    container.append(row);
    return inputs;
}

const sizeFields = fields($('size'),['Width','Height','Depth'],'Bounds in block units');
const newSize = fields($('newSize'),['Width','Height','Depth']);
const rectFields = fields($('rect'),['X','Y','Width','Height'],'Pixel rectangle');
const transforms = Object.fromEntries([
    ['dimensions','Dimensions'],['translation','Translate'],['degrees','Rotate °'],
    ['scale','Scale'],['center','Geometry center']
].map(([key,title]) => [key,fields($('transform'),['X','Y','Z'],title)]));
const read = inputs => inputs.map(input => input.valueAsNumber);
const write = (inputs,values) => inputs.forEach((input,i) => { input.value = Number(values[i].toPrecision(14)); });
const opt = (value,text) => new Option(text,value);
const selected = () => model.parts.find(p => p.id === partId);
const selectedFace = () => selected()?.faces.find(f => f.side === localSide);
const bytesFrom = async response => {
    if (!response.ok) throw Error('Could not read ' + response.url);
    return new Uint8Array(await response.arrayBuffer());
};
$('side').replaceChildren(...sides.map(s => opt(s,s)));
$('tile').replaceChildren(opt('','Custom rectangle'),...sides.map(s => opt(s,s)));
$('rotation').replaceChildren(...[0,90,180,270].map(v => opt(v,v+'° clockwise')));

function addTag(value = '') {
    const row = document.createElement('div');
    row.className = 'row';
    const input = document.createElement('textarea');
    input.rows = 1;
    input.value = value;
    originalTags.set(input,{original:value,display:input.value});
    input.setAttribute('aria-label','Face tag');
    const remove = document.createElement('button');
    remove.type = 'button';
    remove.textContent = 'Remove';
    remove.setAttribute('aria-label','Remove tag');
    remove.onclick = () => row.remove();
    row.append(input,remove);
    $('tags').append(row);
    return input;
}

function atlas() {
    const ctx = $('atlas').getContext('2d');
    ctx.clearRect(0,0,288,192);
    const image = images.get($('texture').value);
    if (!image) return;
    ctx.imageSmoothingEnabled = false;
    ctx.drawImage(image,0,0,288,192);
    ctx.strokeStyle = '#152420';
    ctx.lineWidth = 1;
    for (const side of sides) ctx.strokeRect(...tile(side).map(n => n*3));
    const rectangle = read(rectFields);
    if (rectangle.every(Number.isFinite)) {
        ctx.strokeStyle = '#ffe39c';
        ctx.lineWidth = 2;
        ctx.strokeRect(...rectangle.map(n => n*3));
    }
    $('tile').value = sides.find(s => tile(s).every((n,i) => n === rectangle[i])) || '';
}

function render() {
    if (!view || !model) return;
    view.render({bounds:$('showBounds').checked,tags:$('showTags').checked,selected:selectedFace()?.id});
}

function showSelection() {
    const part = selected(), face = selectedFace();
    $('partForm').hidden = !part;
    $('faceForm').hidden = !face;
    $('empty').hidden = !!part;
    for (const command of ['duplicate','mirror','remove','clear']) $(command).disabled = !part;
    for (const button of $('parts').querySelectorAll('button'))
        button.setAttribute('aria-pressed',String(button.dataset.part === partId));
    if (part) {
        $('partName').value = part.name;
        for (const [key,inputs] of Object.entries(transforms))
            write(inputs,key === 'degrees' ? euler(part.orientation) : part[key]);
    }
    if (face) {
        $('side').value = face.side;
        $('faceId').value = face.id;
        $('texture').replaceChildren(...model.textures.map(t => opt(t.id,t.path.split('/').at(-1))));
        $('texture').value = face.material.texture;
        write(rectFields,face.material.rect);
        $('rotation').value = face.material.rotation;
        $('flipU').checked = face.material.flipU;
        $('flipV').checked = face.material.flipV;
        $('outward').checked = !!face.port;
        $('portName').value = face.port?.name ?? '';
        $('portName').disabled = !face.port;
        $('tags').replaceChildren();
        for (const tag of face.tags) addTag(tag);
        atlas();
    }
    render();
}

function refresh() {
    $('displayName').value = model.name;
    $('blockKey').value = model.key;
    $('reference').value = model.catalogRef ? model.catalogRef.table+':'+model.catalogRef.id : '';
    write(sizeFields,model.size);
    $('parts').replaceChildren(...model.parts.map(part => {
        const item = document.createElement('li');
        const button = document.createElement('button');
        button.textContent = part.name;
        button.dataset.part = part.id;
        button.onclick = () => {partId = part.id; showSelection();};
        item.append(button);
        return item;
    }));
    $('export').disabled = !model.parts.length;
    $('measure').textContent = model.size.join(' × ') + ' blocks · ' + model.parts.length + ' cuboids';
    view.setTextures(images);
    view.setModel(model);
    showSelection();
}

function transact(edit,selection = partId) {
    const next = structuredClone(model);
    edit(next);
    settle(next);
    if (next.parts.length) validate(manifest(next),catalog);
    model = next;
    partId = selection;
    refresh();
    status('Edit applied.');
}

function freshId(prefix) {
    let id;
    do { id = prefix+'-'+(++serial); }
    while (model.parts.some(p => p.id === id) || textures.has(id));
    return id;
}

async function loadProject(files) {
    const pack = inspectFiles(files,catalog);
    const decoded = await Promise.all([...pack.textures].map(async ([id,bytes]) => [id,await imageFrom(bytes)]));
    for (const image of images.values()) image.close();
    images = new Map(decoded);
    textures = pack.textures;
    model = pack.model;
    partId = model.parts[0].id;
    localSide = 'front';
    view.zoom = 1;
    refresh();
    status('Opened '+model.name+'.');
}

async function sample(key) {
    const base = 'samples/'+key+'/';
    const first = await bytesFrom(await fetch(base+'block.json'));
    const json = JSON.parse(new TextDecoder().decode(first));
    const paths = [...json.textures.map(t => t.path),...(json.preview ? [json.preview] : [])];
    const files = await Promise.all(paths.map(async path => [path,await bytesFrom(await fetch(base+path))]));
    await loadProject(new Map([['block.json',first],...files]));
}

async function newProject(key,name,size) {
    const next = createModel(key,name,size);
    settle(next);
    const pixels = await bytesFrom(await fetch('samples/six-face-cube/textures/atlas.png'));
    const image = await imageFrom(pixels);
    for (const old of images.values()) old.close();
    textures = new Map([['starter',pixels]]);
    images = new Map([['starter',image]]);
    next.textures.push({id:'starter',path:'textures/starter.png'});
    model = next;
    partId = undefined;
    view.zoom = 1;
    refresh();
    status('Project created. Add a cuboid to begin.');
}

async function importTexture(bytes) {
    const image = await imageFrom(bytes);
    const id = freshId('texture');
    textures.set(id,bytes);
    images.set(id,image);
    model.textures.push({id,path:'textures/'+id+'.png'});
    view.setTextures(images);
    $('texture').append(opt(id,id+'.png'));
    $('texture').value = id;
    atlas();
    status('Texture imported. Apply face to assign it.');
}

$('new').onclick = () => {
    write(newSize,[1,1,1]);
    $('newDialog').showModal();
};
$('cancelNew').onclick = () => $('newDialog').close();
$('newForm').onsubmit = action(async () => {
    await newProject($('newKey').value,$('newName').value,read(newSize));
    $('newDialog').close();
});
$('projectForm').onsubmit = action(() => transact(next => {
    next.key = $('blockKey').value;
    next.name = $('displayName').value;
    next.size = read(sizeFields);
    delete next.catalogRef;
    const [table,id] = $('reference').value.split(':');
    if (table) next.catalogRef = {table,id:Number(id)};
}));
$('add').onclick = action(() => {
    const id = freshId('part');
    transact(next => next.parts.push(createPart(id,'Cuboid '+serial,
        next.size.map(n => n/2),next.textures[0].id)),id);
});
for (const command of ['duplicate','mirror']) $(command).onclick = action(() => {
    const source = selected(), id = freshId('part');
    transact(next => next.parts.push(copyPart(source,id,command === 'mirror')),id);
});
$('remove').onclick = action(() => {
    const id = partId;
    transact(next => { next.parts = next.parts.filter(p => p.id !== id); },null);
});
$('clear').onclick = () => {partId = undefined; showSelection();};
$('partForm').onsubmit = action(() => transact(next => {
    const part = next.parts.find(p => p.id === partId);
    part.name = $('partName').value;
    for (const [key,inputs] of Object.entries(transforms)) {
        if (key === 'degrees') {
            const degrees = read(inputs), previous = euler(part.orientation);
            if (degrees.some((v,i) => Math.abs(v-previous[i]) > 1e-9)) part.orientation = quaternion(degrees);
        } else part[key] = read(inputs);
    }
}));
$('side').onchange = () => {localSide = $('side').value; showSelection();};
$('texture').onchange = atlas;
for (const input of rectFields) input.oninput = atlas;
function chooseTile(side) { write(rectFields,tile(side)); atlas(); }
$('tile').onchange = () => {if ($('tile').value) chooseTile($('tile').value);};
$('atlas').onclick = event => {
    const box = $('atlas').getBoundingClientRect();
    const x = Math.floor(3*(event.clientX-box.left)/box.width);
    const y = Math.floor(2*(event.clientY-box.top)/box.height);
    if (sides[y*3+x]) chooseTile(sides[y*3+x]);
};
$('addTag').onclick = () => addTag().focus();
$('outward').onchange = () => {$('portName').disabled = !$('outward').checked;};
$('faceForm').onsubmit = action(() => transact(next => {
    const face = next.parts.find(p => p.id === partId).faces.find(f => f.side === localSide);
    face.material = {texture:$('texture').value,rect:read(rectFields),
        rotation:Number($('rotation').value),flipU:$('flipU').checked,flipV:$('flipV').checked};
    face.tags = [...$('tags').querySelectorAll('textarea')].map(input => {
        const {original,display} = originalTags.get(input);
        return input.value === display ? original : input.value;
    });
    if ($('outward').checked) face.port = {id:face.port?.id ?? portId(face),name:$('portName').value || null};
    else delete face.port;
}));
$('importTexture').onclick = () => $('textureInput').click();
$('textureInput').onchange = action(async () => {
    const file = $('textureInput').files[0];
    $('textureInput').value = '';
    if (file) await importTexture(new Uint8Array(await file.arrayBuffer()));
});
$('useCatalog').onclick = action(async () => {
    const ref = model.catalogRef;
    if (!ref) throw Error('Apply an existing catalog reference in Project first.');
    const entry = catalog[ref.table].find(item => item.id === ref.id);
    await importTexture(await bytesFrom(await fetch('/catalog/'+entry.texture)));
});
$('openZip').onclick = () => $('zipInput').click();
$('openFolder').onclick = () => $('folderInput').click();
$('zipInput').onchange = action(async () => {
    const file = $('zipInput').files[0];
    $('zipInput').value = '';
    if (file) await loadProject(unzip(new Uint8Array(await file.arrayBuffer())));
});
$('folderInput').onchange = action(async () => {
    const input = $('folderInput');
    const selected = [...input.files];
    input.value = '';
    if (!selected.length) return;
    const files = await Promise.all(selected.map(async file =>
        [file.webkitRelativePath.split('/').slice(1).join('/'),new Uint8Array(await file.arrayBuffer())]));
    await loadProject(new Map(files));
});
$('export').onclick = action(async () => {
    const project = model, pixels = textures;
    view.render();
    const preview = await new Promise(resolve => canvas.toBlob(resolve,'image/png'));
    render();
    const files = packFiles(project,pixels,catalog,preview ? new Uint8Array(await preview.arrayBuffer()) : null);
    const url = URL.createObjectURL(zip(files));
    const link = document.createElement('a');
    link.href = url;
    link.download = project.key+'.zip';
    link.click();
    setTimeout(() => URL.revokeObjectURL(url),60000);
    status('Exported '+link.download+'.');
});
for (const button of $('views').querySelectorAll('button')) button.onclick = () => {
    view.mode = button.dataset.view;
    view.zoom = 1;
    for (const control of $('views').querySelectorAll('button'))
        control.setAttribute('aria-pressed',String(control === button));
    render();
};
$('showBounds').onchange = $('showTags').onchange = render;

let drag;
canvas.onpointerdown = event => {
    if (event.button !== 0) return;
    drag = {id:event.pointerId,x:event.clientX,y:event.clientY,yaw:view.yaw,pitch:view.pitch,moved:false};
    canvas.setPointerCapture(event.pointerId);
};
canvas.onpointermove = event => {
    if (drag?.id !== event.pointerId) return;
    const dx = event.clientX-drag.x, dy = event.clientY-drag.y;
    drag.moved ||= Math.hypot(dx,dy)>4;
    if (drag.moved && view.mode === 'perspective') {
        view.yaw = drag.yaw-dx*.009;
        view.pitch = Math.max(-1.45,Math.min(1.45,drag.pitch+dy*.009));
        render();
    }
};
canvas.onpointercancel = () => {drag = undefined;};
canvas.onpointerup = event => {
    if (drag?.id !== event.pointerId) return;
    if (!drag.moved) {
        const hit = view.pick(event);
        partId = hit?.part.id;
        if (hit) localSide = hit.face.side;
        showSelection();
    }
    drag = undefined;
};
canvas.addEventListener('wheel',event => {
    event.preventDefault();
    view.zoom = Math.max(.25,Math.min(2,view.zoom*Math.exp(-event.deltaY*.001)));
    render();
},{passive:false});
new ResizeObserver(render).observe(canvas);
for (const [key,name] of examples) {
    const button = document.createElement('button');
    button.textContent = name;
    button.onclick = action(() => sample(key));
    $('examples').append(button);
}

async function init() {
    view = new View(canvas,$('markers'));
    const response = await fetch('/catalog/catalog.json').catch(() => null);
    if (response?.ok) {
        const data = await response.json();
        if (data.schema === 2 && Array.isArray(data.items) && Array.isArray(data.blocks)) {
            catalog = data;
            for (const table of ['blocks','items']) {
                const group = document.createElement('optgroup');
                group.label = table === 'blocks' ? 'Blocks' : 'Items';
                group.append(...data[table].map(entry => opt(table+':'+entry.id,entry.name+' #'+entry.id)));
                $('reference').append(group);
            }
        }
    }
    await newProject('untitled-block','Untitled block',[1,1,1]);
    $('new').click();
}
init().catch(error => status(error.message,true));
