const assert = require('node:assert/strict');
const {readFile, mkdir, writeFile} = require('node:fs/promises');
const path = require('node:path');
const {test} = require('node:test');
const {spawn} = require('node:child_process');
const {chromium} = require(process.env.PLAYWRIGHT_MODULE || 'playwright');

const output = path.join(__dirname, 'dev', 'evidence');
const makeFile = (blocks, chests = [], sockets = []) => ({
    name: 'fixture.prefab.json',
    mimeType: 'application/json',
    buffer: Buffer.from(JSON.stringify({
        format: 'darkcraft-prefab', version: 1, catalogSchema: 2, geometrySchema: 1,
        name: 'Verification room', blocks, chests, sockets,
    })),
});
const clickCenter = async page => {
    const box = await page.locator('#scene').boundingBox();
    await page.mouse.click(box.x + box.width / 2, box.y + box.height / 2);
};

function openServer(t) {
    if (process.env.PREFAB_URL) return process.env.PREFAB_URL;
    const child = spawn(process.env.PREFAB_PYTHON || 'python', ['serve.py', '--port', '0'],
        {cwd: __dirname, windowsHide:true});
    t.after(() => child.kill());
    return new Promise((resolve, reject) => {
        child.once('error', reject);
        child.once('exit', code => reject(Error('Editor server exited with code ' + code)));
        child.stdout.on('data', output => {
            const url = output.toString().match(/http:\/\/127\.0\.0\.1:\d+/);
            if (url) resolve(url[0]);
        });
    });
}

test('Chromium designer workflow, software or hardware WebGL, and isolated F1 queue', {timeout: 90000}, async t => {
    await mkdir(output, {recursive:true});
    const url = await openServer(t);
    const browser = await chromium.launch({executablePath: process.env.CHROMIUM_PATH || undefined,
        args: ['--enable-unsafe-swiftshader']});
    try {
        const page = await browser.newPage({viewport:{width:1440,height:900}, acceptDownloads:true});
        const failures = [];
        page.on('pageerror', error => failures.push(error.message));
        page.on('dialog', dialog => dialog.accept());
        await page.goto(url);
        await page.waitForFunction(() => document.querySelector('#status').textContent === 'Ready');
        await page.getByRole('searchbox', {name:'Search blocks'}).fill('Timber');
        const timber = page.getByRole('button', {name:'Timber #4'});
        assert.equal(await timber.count(), 1);
        await timber.click();
        await clickCenter(page);
        assert.match(await page.locator('#stats').textContent(), /^1 blocks/);
        await page.getByRole('button', {name:'Erase', exact:true}).click();
        await clickCenter(page);
        assert.match(await page.locator('#stats').textContent(), /^0 blocks/);
        await page.getByRole('button', {name:'Undo', exact:true}).click();
        assert.match(await page.locator('#stats').textContent(), /^1 blocks/);

        await page.locator('#file').setInputFiles(makeFile([[0,0,0,18]], [],
            [{name:'East entry', at:[1,0,0], facing:'east'}]));
        await page.getByRole('button', {name:'Inspect', exact:true}).click();
        await clickCenter(page);
        await page.getByRole('button', {name:'Edit chest loot rules'}).click();
        await page.getByRole('searchbox', {name:'Search chest item IDs'}).fill('slate');
        await page.getByRole('checkbox', {name:'allow item 1', exact:true}).check();
        await page.getByRole('checkbox', {name:'deny item 1', exact:true}).check();
        await page.getByRole('button', {name:'Apply rules'}).click();
        await page.waitForFunction(() => document.querySelector('#selection').textContent.includes('1 allowed · 1 denied'));
        await page.locator('#merge-file').setInputFiles(makeFile([[1,0,0,24]], [],
            [{name:'West entry', at:[0,0,0], facing:'west'}]));
        await page.getByRole('button', {name:'Snap rooms'}).click();
        await page.waitForFunction(() => document.querySelector('#stats').textContent.startsWith('2 blocks'));
        const downloadPromise = page.waitForEvent('download');
        await page.getByRole('button', {name:'Export JSON'}).click();
        const download = await downloadPromise;
        const downloaded = JSON.parse(await readFile(await download.path(), 'utf8'));
        assert.deepEqual(downloaded.blocks, [[0,0,0,18], [3,0,0,24]]);
        assert.deepEqual(downloaded.chests, [{at:[0,0,0],allow:[1],deny:[1]}]);
        await page.locator('#file').setInputFiles(await download.path());
        await page.waitForFunction(() => document.querySelector('#status').textContent.startsWith('Opened '));
        assert.match(await page.locator('#stats').textContent(), /^2 blocks/);
        await page.getByRole('button', {name:'Example', exact:true}).click();
        await page.getByRole('searchbox', {name:'Search blocks'}).fill('');
        await page.screenshot({path:path.join(output,'editor.png')});

        const box = await page.locator('#scene').boundingBox();
        const x = box.x + box.width * .45, y = box.y + box.height * .45;
        await page.mouse.move(x,y);
        await page.mouse.down({button:'right'});
        await page.mouse.move(x + 60, y + 15, {steps:10});
        await page.mouse.up({button:'right'});
        await page.mouse.down({button:'middle'});
        await page.mouse.move(x + 80, y + 25, {steps:6});
        await page.mouse.up({button:'middle'});
        await page.mouse.wheel(0, -80);
        await page.keyboard.press('F1');
        await page.getByRole('dialog', {name:'', exact:true}).filter({hasText:'Prefab Builder report'}).waitFor();
        const text = await page.locator('#status').textContent();
        const id = text.split(' · ').at(-1);
        const queue = path.join(__dirname, 'dev', 'bugs', id);
        const original = await readFile(path.join(queue,'screenshot.png'));
        assert.equal(original.subarray(1,4).toString(), 'PNG');
        await page.getByRole('textbox', {name:'Bug description'}).fill('Automated prefab builder screenshot verification');
        const preview = await page.locator('#annotation-canvas').boundingBox();
        await page.mouse.move(preview.x + preview.width * .4, preview.y + preview.height * .4);
        await page.mouse.down();
        await page.mouse.move(preview.x + preview.width * .62, preview.y + preview.height * .5, {steps:6});
        await page.mouse.up();
        await page.getByRole('button', {name:'Text', exact:true}).click();
        await page.getByRole('textbox', {name:'Annotation text'}).fill('Window preview');
        await page.mouse.click(preview.x + preview.width * .4, preview.y + preview.height * .55);
        await page.screenshot({path:path.join(output,'f1-preview.png')});
        await page.getByRole('button', {name:'Save notes'}).click();
        await page.waitForFunction(() => document.querySelector('#status').textContent.startsWith('Saved report notes'));
        const report = JSON.parse(await readFile(path.join(queue, 'report.json')));
        assert.equal(report.app, 'DarkCraft Prefab Builder');
        assert.equal(report.description, 'Automated prefab builder screenshot verification');
        assert.equal(report.annotated, 'annotated.png');
        assert.equal(report.context.prefab, 'Wayfarer cabin');
        assert.notEqual(report.context.camera.yaw, .72);
        assert.notDeepEqual(await readFile(path.join(queue,'annotated.png')), original);
        assert.deepEqual(await readFile(path.join(queue,'screenshot.png')), original);

        await page.keyboard.press('F1');
        await page.locator('#report-dialog').waitFor();
        const secondId = (await page.locator('#status').textContent()).split(' · ').at(-1);
        assert.notEqual(secondId, id);
        await page.getByRole('button', {name:'Done without notes'}).click();
        const secondReport = JSON.parse(await readFile(path.join(__dirname, 'dev','bugs',secondId,'report.json')));
        assert.equal(secondReport.description, '');

        await page.setViewportSize({width:1920,height:1080});
        const measurements = await page.evaluate(async () => {
            const [{createPrefab, writeCell}, {makeGeometry}, {View}] = await Promise.all(
                ['/model.mjs','/mesh.mjs','/view.mjs'].map(file => import(file)));
            const geometry = makeGeometry(await (await fetch('/geometry.json')).json());
            const catalog = await (await fetch('/catalog/catalog.json')).json();
            const fixture = createPrefab();
            for (let x = -30; x < 30; x++) for (let z = -30; z < 30; z++) {
                writeCell(fixture,[x,0,z],26);
                if (x % 3 === 0 && z % 3 === 0) {
                    writeCell(fixture,[x,1,z],4);
                    writeCell(fixture,[x,2,z],42);
                }
            }
            const canvas = document.createElement('canvas');
            canvas.style.cssText = 'position:fixed;inset:0;width:100vw;height:100vh';
            document.body.append(canvas);
            const view = new View(canvas);
            await view.textures(new Map(catalog.blocks.map(block => [block.id,block])));
            view.frame(fixture.cells);
            const gl = view.gl;
            const extension = gl.getExtension('WEBGL_debug_renderer_info');
            const renderer = gl.getParameter(extension ? extension.UNMASKED_RENDERER_WEBGL : gl.RENDERER);
            const meshMs = [], drawMs = [];
            for (let i = 0; i < 13; i++) {
                const start = performance.now();
                view.setMesh(fixture, geometry);
                if (i > 2) meshMs.push(performance.now() - start);
            }
            const pixel = new Uint8Array(4);
            for (let i = 0; i < 80; i++) {
                view.yaw += .012;
                const start = performance.now();
                view.draw(0, null, []);
                gl.readPixels(canvas.width >> 1, canvas.height >> 1, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
                if (i >= 20) drawMs.push(performance.now() - start);
            }
            function summary(values) {
                values.sort((a,b) => a-b);
                const pct = n => values[Math.ceil(n * values.length) - 1];
                return {samples:values.length,p50:pct(.5),p95:pct(.95),p99:pct(.99)};
            }
            const result = {
                renderer, resolution:[canvas.width,canvas.height], cells:fixture.cells.size,
                meshBuildMs:summary(meshMs), orbitDrawAndReadbackMs:summary(drawMs),
                glError:gl.getError(),
            };
            canvas.remove();
            return result;
        });
        assert.equal(measurements.glError, 0);
        await writeFile(path.join(output,'benchmark.json'), JSON.stringify(measurements, null, 2) + '\n');
        t.diagnostic(JSON.stringify(measurements));
        assert.deepEqual(failures, []);
    } finally {
        await browser.close();
    }
});
