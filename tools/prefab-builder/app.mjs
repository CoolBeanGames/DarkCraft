import {AIR, CHEST, LIMIT, DIRECTIONS, add, key, validCell, createPrefab, writeCell,
    catalogIndex, serialize, deserialize, snapPrefab} from './model.mjs';
import {makeGeometry} from './mesh.mjs';
import {View} from './view.mjs';

const $ = id => document.getElementById(id);
const status = (message, error = false) => {
    $('status').textContent = message;
    $('status').classList.toggle('error', error);
};
const run = async action => {
    try { await action(); }
    catch (error) { status(error.message, true); }
};
const fetchJSON = async path => {
    const response = await fetch(path);
    if (!response.ok) throw Error('Could not load ' + path);
    return response.json();
};
const matches = (record, query) => record.name.toLowerCase().includes(query) || String(record.id).includes(query);
const option = (value, text) => new Option(text, value);

async function start() {
    const [rawCatalog, rawGeometry] = await Promise.all([fetchJSON('/catalog/catalog.json'), fetchJSON('/geometry.json')]);
    const catalog = catalogIndex(rawCatalog), geometry = makeGeometry(rawGeometry);
    const canvas = $('scene'), view = new View(canvas);
    await view.textures(catalog.blocks);

    let prefab = createPrefab(), selected = 1, tool = 'paint', layer = 0;
    let selection = null, hover = null, gesture = null, framePending = false, meshDirty = true;
    let saved = JSON.stringify(serialize(prefab)), editRevision = 0;
    let undo = [], redo = [];
    const snapshot = () => structuredClone(serialize(prefab));
    const visibleCells = () => $('cutaway').checked
        ? new Map([...prefab.cells].filter(([, row]) => row[1] <= layer)) : prefab.cells;
    const changedSinceSave = () => JSON.stringify(serialize(prefab)) !== saved;
    const confirmDiscard = () => !changedSinceSave() || confirm('Discard changes since the last export or open?');

    function requestDraw(rebuild = false) {
        meshDirty ||= rebuild;
        if (framePending) return;
        framePending = true;
        requestAnimationFrame(() => {
            framePending = false;
            draw();
        });
    }
    function draw() {
        if (meshDirty) {
            view.setMesh({...prefab, cells: visibleCells()}, geometry);
            meshDirty = false;
        }
        const focus = hover && {at: hover, color: tool === 'erase' ? [1,.4,.32,1] : [1,.78,.42,1]};
        const sockets = $('cutaway').checked ? prefab.sockets.filter(s => s.at[1] <= layer) : prefab.sockets;
        view.draw(layer, focus, sockets);
    }
    function record(before) {
        undo.push(before);
        if (undo.length > 35) undo.shift();
        redo = [];
        editRevision++;
        refresh(true);
    }
    function history(from, to) {
        if (!from.length) return;
        to.push(snapshot());
        prefab = deserialize(from.pop(), catalog);
        editRevision++;
        selection = hover = null;
        refresh(true);
    }
    function refresh(rebuild = false) {
        $('name').value = prefab.name;
        $('stats').textContent = prefab.cells.size + ' blocks · ' + prefab.sockets.length + ' sockets';
        $('undo').disabled = !undo.length;
        $('redo').disabled = !redo.length;
        $('merge').disabled = !prefab.sockets.length;
        refreshSelection();
        $('sockets').replaceChildren(...prefab.sockets.map(socket => {
            const row = document.createElement('div');
            row.className = 'socket-row';
            const label = document.createElement('span');
            label.textContent = socket.name + ' · ' + socket.facing + ' · ' + key(socket.at);
            const remove = document.createElement('button');
            remove.textContent = '×';
            remove.setAttribute('aria-label', 'Remove ' + socket.name);
            remove.onclick = () => {
                const before = snapshot();
                prefab.sockets = prefab.sockets.filter(entry => entry !== socket);
                record(before);
            };
            row.append(label, remove);
            return row;
        }));
        requestDraw(rebuild);
    }
    function refreshSelection() {
        const pane = $('selection');
        const row = selection && prefab.cells.get(key(selection));
        pane.textContent = row ? catalog.blocks.get(row[3]).name + ' #' + row[3] + ' · ' + key(selection)
            : 'Click a cell with Inspect.';
        if (row) {
            const sample = document.createElement('button');
            sample.textContent = 'Pick block';
            sample.onclick = () => { selected = row[3]; palette(); activate('paint'); };
            pane.append(document.createElement('p'), sample);
        }
        if (row?.[3] === CHEST) {
            const edit = document.createElement('button');
            edit.textContent = 'Edit chest loot rules';
            const rule = prefab.chests.get(key(selection));
            const counts = document.createElement('p');
            counts.textContent = (rule?.allow.length ?? 0) + ' allowed · ' + (rule?.deny.length ?? 0) + ' denied';
            edit.onclick = () => openChest(selection);
            pane.append(counts, edit);
        }
    }
    const blocks = [...catalog.blocks.values()].filter(block => block.id !== AIR);
    const paletteButtons = new Map(blocks.map(block => {
        const button = document.createElement('button');
        button.className = 'block';
        const thumbnail = document.createElement('span');
        thumbnail.className = 'thumb';
        thumbnail.style.backgroundImage = 'url("/catalog/' + block.texture + '")';
        const label = document.createElement('span');
        label.textContent = block.name;
        const numeric = document.createElement('small');
        numeric.textContent = '#' + block.id;
        button.append(thumbnail, label, numeric);
        button.onclick = () => {
            selected = block.id;
            for (const [id, element] of paletteButtons) element.setAttribute('aria-current', id === selected);
            activate('paint');
            status('Selected ' + block.name + ' (#' + block.id + ')');
        };
        return [block.id, button];
    }));
    function palette() {
        const query = $('search').value.trim().toLowerCase().replace(/^#/, '');
        const found = blocks.filter(block => matches(block, query));
        $('block-count').textContent = found.length + '/' + blocks.length;
        for (const [id, element] of paletteButtons) element.setAttribute('aria-current', id === selected);
        $('blocks').replaceChildren(...found.map(block => paletteButtons.get(block.id)));
    }
    function activate(next) {
        tool = next;
        for (const button of $('tools').querySelectorAll('button'))
            button.setAttribute('aria-pressed', tool === button.dataset.tool);
        hover = null;
        requestDraw();
    }
    $('tools').onclick = event => {
        const next = event.target.dataset.tool;
        if (next) activate(next);
    };
    $('search').oninput = palette;
    $('frame').onclick = () => { view.frame(prefab.cells); requestDraw(); };
    $('undo').onclick = () => history(undo, redo);
    $('redo').onclick = () => history(redo, undo);
    $('layer').oninput = () => {
        if ($('layer').value === '') return;
        layer = Math.max(-LIMIT, Math.min(LIMIT - 1, Math.trunc(Number($('layer').value) || 0)));
        hover = null;
        requestDraw($('cutaway').checked);
    };
    $('layer').onchange = () => { $('layer').value = layer; };
    $('cutaway').onchange = () => { hover = null; requestDraw(true); };
    $('name').onchange = () => {
        const value = $('name').value.trim() || 'Untitled prefab';
        if (value === prefab.name) { $('name').value = value; return; }
        const before = snapshot();
        prefab.name = value;
        record(before);
    };
    function replace(next, fromFile = true) {
        prefab = next;
        undo = []; redo = []; selection = hover = null;
        saved = fromFile ? JSON.stringify(serialize(prefab)) : '';
        editRevision++;
        layer = 0;
        $('layer').value = layer;
        view.frame(prefab.cells);
        refresh(true);
    }
    $('new').onclick = () => { if (confirmDiscard()) { replace(createPrefab()); status('New prefab'); } };
    $('open').onclick = () => $('file').click();
    $('file').onchange = () => run(async () => {
        const file = $('file').files[0];
        $('file').value = '';
        if (!file) return;
        const incoming = await readPrefab(file);
        if (confirmDiscard()) { replace(incoming); status('Opened ' + file.name); }
    });
    async function readPrefab(file) {
        if (file.size > 32 * 1024 * 1024) throw Error('Prefab JSON exceeds 32 MB.');
        return deserialize(JSON.parse(await file.text()), catalog);
    }
    $('save').onclick = () => {
        $('name').onchange();
        const value = serialize(prefab);
        const url = URL.createObjectURL(new Blob([JSON.stringify(value, null, 2) + '\n'], {type: 'application/json'}));
        const link = document.createElement('a');
        link.href = url;
        link.download = (prefab.name.toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '') || 'prefab') + '.prefab.json';
        link.click();
        setTimeout(() => URL.revokeObjectURL(url), 1000);
        saved = JSON.stringify(value);
        status('Exported ' + link.download);
    };
    $('example').onclick = () => {
        if (!confirmDiscard()) return;
        replace(exampleCabin(), false);
        view.yaw = 2.45;
        view.distance *= .86;
        status('Loaded example cabin');
    };

    let chestSession;
    function openChest(at) {
        const existing = prefab.chests.get(key(at));
        chestSession = {at: at.slice(), allow: new Set(existing?.allow), deny: new Set(existing?.deny)};
        $('chest-location').textContent = 'Chest at ' + key(at);
        $('item-search').value = '';
        renderItems();
        $('chest-dialog').returnValue = '';
        $('chest-dialog').showModal();
    }
    function renderItems() {
        const query = $('item-search').value.trim().toLowerCase().replace(/^#/, '');
        $('items').replaceChildren(...[...catalog.items.values()].filter(item => matches(item, query)).map(item => {
            const row = document.createElement('div');
            row.className = 'rule-row';
            const title = document.createElement('span');
            title.textContent = item.name + ' #' + item.id;
            row.append(title);
            for (const list of ['allow', 'deny']) {
                const label = document.createElement('label');
                const input = document.createElement('input');
                input.type = 'checkbox';
                input.setAttribute('aria-label', list + ' item ' + item.id);
                input.checked = chestSession[list].has(item.id);
                input.onchange = () => input.checked ? chestSession[list].add(item.id) : chestSession[list].delete(item.id);
                label.append(input, list === 'allow' ? 'Allow' : 'Deny');
                row.append(label);
            }
            return row;
        }));
    }
    $('item-search').oninput = renderItems;
    $('chest-dialog').onclose = () => {
        if ($('chest-dialog').returnValue !== 'save') return;
        const before = snapshot();
        const {at, allow, deny} = chestSession;
        prefab.chests.set(key(at), {at, allow: [...allow].sort((a,b) => a-b), deny: [...deny].sort((a,b) => a-b)});
        record(before);
        status('Updated randomized chest rules');
    };

    let incoming;
    $('merge').onclick = () => $('merge-file').click();
    $('merge-file').onchange = () => run(async () => {
        const file = $('merge-file').files[0];
        $('merge-file').value = '';
        if (!file) return;
        incoming = await readPrefab(file);
        if (!incoming.sockets.length) throw Error('The incoming prefab has no sockets.');
        $('target-socket').replaceChildren(...prefab.sockets.map(s => option(s.name, s.name + ' (' + s.facing + ')')));
        populateIncomingSockets();
        $('snap-dialog').returnValue = '';
        $('snap-dialog').showModal();
    });
    function populateIncomingSockets() {
        const current = prefab.sockets.find(s => s.name === $('target-socket').value);
        const options = incoming.sockets.filter(s => key(add(DIRECTIONS[s.facing], DIRECTIONS[current.facing])) === '0,0,0');
        $('source-socket').replaceChildren(...(options.length
            ? options.map(s => option(s.name, s.name + ' (' + s.facing + ')'))
            : [option('', 'No opposing sockets')]));
        $('snap-dialog').querySelector('button[value="snap"]').disabled = !options.length;
    }
    $('target-socket').onchange = populateIncomingSockets;
    $('snap-dialog').onclose = () => run(() => {
        if ($('snap-dialog').returnValue !== 'snap') return;
        const before = snapshot();
        snapPrefab(prefab, incoming, $('target-socket').value, $('source-socket').value);
        view.frame(prefab.cells);
        record(before);
        status('Snapped ' + incoming.name);
    });
    function placeSocket(at) {
        if (!validCell(at)) return;
        let next = 1;
        while (prefab.sockets.some(s => s.name === 'Socket ' + next)) next++;
        const name = $('socket-name').value.trim() || 'Socket ' + next;
        if (prefab.sockets.some(s => s.name === name)) { status('Socket name already exists.', true); return; }
        const before = snapshot();
        prefab.sockets.push({name, at, facing: $('facing').value});
        $('socket-name').value = '';
        record(before);
        status('Added socket ' + name);
    }

    function pick(event, baseline = visibleCells()) {
        const result = view.pick(event, baseline, layer, $('slice').checked);
        return tool === 'paint' || tool === 'socket' ? result.place : result.hit;
    }
    function paint(event) {
        hover = pick(event, gesture.baseline);
        if (!validCell(hover)) return;
        const id = tool === 'erase' ? AIR : selected;
        const old = prefab.cells.get(key(hover))?.[3] ?? AIR;
        if (id === old || (tool === 'paint' && old !== AIR && !$('slice').checked)) return;
        gesture.before ??= snapshot();
        writeCell(prefab, hover, id);
        requestDraw(true);
    }
    canvas.oncontextmenu = event => event.preventDefault();
    canvas.onpointerdown = event => {
        if (gesture) return;
        const {button, shiftKey, pointerId, clientX, clientY} = event;
        if (button > 2) return;
        canvas.focus({preventScroll: true});
        const mode = button === 1 || shiftKey ? 'pan' : button === 2 ? 'orbit' : tool;
        if (mode === 'socket') { placeSocket(pick(event)); return; }
        if (mode === 'inspect') { selection = pick(event); refreshSelection(); return; }
        gesture = {mode, pointerId, x: clientX, y: clientY};
        canvas.setPointerCapture(pointerId);
        if (mode === 'paint' || mode === 'erase') {
            gesture.baseline = new Map(visibleCells());
            paint(event);
        }
    };
    canvas.onpointermove = event => {
        if (!gesture) { hover = pick(event); requestDraw(); return; }
        if (event.pointerId !== gesture.pointerId) return;
        const dx = event.clientX - gesture.x, dy = event.clientY - gesture.y;
        gesture.x = event.clientX;
        gesture.y = event.clientY;
        if (gesture.mode === 'orbit') {
            hover = null;
            view.yaw -= dx * .009;
            view.pitch = Math.max(-1.52, Math.min(1.52, view.pitch + dy * .009));
        } else if (gesture.mode === 'pan') {
            hover = null;
            const {right, up} = view.basis();
            const speed = view.distance / Math.max(canvas.clientHeight, 1);
            view.target = view.target.map((n, i) => Math.max(-LIMIT, Math.min(LIMIT,
                n + (-dx * right[i] + dy * up[i]) * speed)));
        } else paint(event);
        requestDraw();
    };
    const release = event => {
        if (!gesture || gesture.pointerId !== event.pointerId) return;
        const {before} = gesture;
        gesture = null;
        if (before) record(before);
        hover = null;
        requestDraw();
    };
    canvas.onpointerup = canvas.onpointercancel = canvas.onlostpointercapture = release;
    canvas.onpointerleave = () => { if (!gesture) { hover = null; requestDraw(); } };
    canvas.addEventListener('wheel', event => {
        event.preventDefault();
        view.distance = Math.max(1.5, Math.min(720, view.distance * Math.exp(event.deltaY * .001)));
        hover = null;
        requestDraw();
    }, {passive: false});

    const report = setupReporting(() => {
        draw();
        return {
            screenshot: canvas.toDataURL('image/png'),
            context: {prefab: prefab.name, cell_count: prefab.cells.size, build_y: layer, tool,
                selected_block: selected, viewport: [canvas.width, canvas.height], edit_revision: editRevision,
                camera: {target: view.target, yaw: view.yaw, pitch: view.pitch, zoom_distance: view.distance}},
        };
    });
    $('report').onclick = report;
    window.addEventListener('keydown', event => {
        if (event.key === 'F1') { event.preventDefault(); if (!event.repeat) report(); return; }
        if (gesture || document.querySelector('dialog[open]') || /INPUT|TEXTAREA|SELECT/.test(event.target.tagName)) return;
        const letter = event.key.toLowerCase();
        if (event.ctrlKey && ['z','y','s'].includes(letter)) {
            event.preventDefault();
            if (letter === 's') $('save').click();
            else if (letter === 'y' || event.shiftKey) history(redo, undo);
            else history(undo, redo);
        } else if (letter === 'f') $('frame').click();
        else if ('1234'.includes(letter) && letter.length === 1) activate(['paint','erase','inspect','socket'][+letter - 1]);
    });
    window.addEventListener('beforeunload', event => {
        if (changedSinceSave()) { event.preventDefault(); event.returnValue = ''; }
    });
    new ResizeObserver(() => requestDraw()).observe(canvas);
    palette();
    refresh(true);
    status('Ready');
}

function setupReporting(capture) {
    const dialog = $('report-dialog'), preview = $('annotation-canvas'), ctx = preview.getContext('2d');
    let id, pending = false, tool, original, last, touched;
    function mode(value) {
        tool = value;
        $('pen').setAttribute('aria-pressed', value === 'pen');
        $('annotation-mode').setAttribute('aria-pressed', value === 'text');
    }
    function reset() {
        ctx.drawImage(original, 0, 0);
        last = null;
        touched = false;
    }
    async function post(path, payload) {
        const response = await fetch(path, {method:'POST', headers:{'Content-Type':'application/json'},
            body: JSON.stringify(payload)});
        const data = await response.json();
        if (!response.ok) throw Error(data.error || 'Could not save report.');
        return data;
    }
    function position(event) {
        const rect = preview.getBoundingClientRect();
        return [(event.clientX - rect.left) * preview.width / rect.width,
            (event.clientY - rect.top) * preview.height / rect.height];
    }
    $('pen').onclick = () => mode('pen');
    $('annotation-mode').onclick = () => mode('text');
    $('clear-annotation').onclick = reset;
    preview.onpointerdown = event => {
        const point = position(event);
        if (tool === 'text') {
            const text = $('annotation').value.trim();
            if (text) {
                ctx.font = Math.max(18, preview.width / 48) + 'px system-ui';
                ctx.strokeStyle = '#151312';
                ctx.lineWidth = 3;
                ctx.strokeText(text, ...point);
                ctx.fillStyle = '#ffd084';
                ctx.fillText(text, ...point);
                touched = true;
            }
            return;
        }
        preview.setPointerCapture(event.pointerId);
        last = point;
    };
    preview.onpointermove = event => {
        if (!last) return;
        const point = position(event);
        ctx.beginPath();
        ctx.moveTo(...last);
        ctx.lineTo(...point);
        ctx.lineWidth = Math.max(3, preview.width / 240);
        ctx.lineCap = 'round';
        ctx.strokeStyle = '#ff7354';
        ctx.stroke();
        last = point;
        touched = true;
    };
    preview.onlostpointercapture = () => { last = null; };
    dialog.onclose = () => {
        if (dialog.returnValue !== 'save') return;
        const reportId = id;
        const body = {description: $('note').value, annotated: touched ? preview.toDataURL('image/png') : null};
        pending = true;
        run(async () => {
            try { await post('/api/reports/' + reportId, body); status('Saved report notes · ' + reportId); }
            catch (error) {
                dialog.returnValue = '';
                dialog.showModal();
                throw error;
            } finally { pending = false; }
        });
    };
    return () => {
        if (pending || document.querySelector('dialog[open]')) return;
        pending = true;
        run(async () => {
            try {
                const data = capture();
                const response = await post('/api/reports', data);
                id = response.id;
                status('Captured builder report · ' + id);
                original = new Image();
                original.src = data.screenshot;
                await original.decode();
                preview.width = original.width;
                preview.height = original.height;
                reset();
                mode('pen');
                $('note').value = $('annotation').value = '';
                dialog.returnValue = '';
                dialog.showModal();
            } finally { pending = false; }
        });
    };
}

function exampleCabin() {
    const cabin = createPrefab('Wayfarer cabin');
    const put = (x, y, z, id) => writeCell(cabin, [x,y,z], id);
    for (let x = -4; x <= 4; x++) for (let z = -3; z <= 3; z++) put(x,0,z,13);
    for (let y = 1; y <= 3; y++) for (let x = -4; x <= 4; x++) for (let z = -3; z <= 3; z++) {
        if (Math.abs(x) !== 4 && Math.abs(z) !== 3) continue;
        if (x === 0 && z === -3 && y < 3) { put(x,y,z,y === 1 ? 21 : 27); continue; }
        const corner = Math.abs(x) === 4 && Math.abs(z) === 3;
        const window = y === 2 && ((Math.abs(z) === 3 && Math.abs(x) === 2) || (Math.abs(x) === 4 && Math.abs(z) <= 1));
        put(x,y,z,corner ? 4 : window ? 42 : 16);
    }
    for (let x = -5; x <= 5; x++) for (let z = -4; z <= 4; z++) {
        const distance = Math.abs(x);
        put(x,4 + Math.floor((5 - distance) / 2),z,distance === 5 ? 4 : 26);
    }
    for (let y = 4; y <= 7; y++) put(-2,y,-1,13);
    put(0,0,-4,24);
    put(-3,1,0,18);
    put(3,2,3,52);
    put(-2,1,4,39);
    put(-3,1,4,39);
    put(3,0,4,46);
    cabin.chests.set('-3,1,0', {at: [-3,1,0], allow: [1], deny: []});
    cabin.sockets.push({name:'Entrance', at:[0,1,-4], facing:'north'});
    return cabin;
}

run(start);
