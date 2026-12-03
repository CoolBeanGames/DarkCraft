const assert = require('node:assert/strict');
const {test} = require('node:test');
const {spawn} = require('node:child_process');
const {mkdir,writeFile} = require('node:fs/promises');
const path = require('node:path');
const {chromium} = require(process.env.PLAYWRIGHT_MODULE || 'playwright');

const output = path.join(__dirname,'dev','evidence');
function launchServer(t) {
    const child = spawn('python',['serve.py','--port','0'],{cwd:__dirname,windowsHide:true});
    t.after(() => child.kill());
    return new Promise((resolve,reject) => {
        child.once('error',reject);
        child.once('exit',code => reject(Error('Server exited '+code)));
        child.stdout.on('data',chunk => {
            const url = chunk.toString().match(/http:\/\/127\.0\.0\.1:\d+/);
            if (url) resolve(url[0]);
        });
    });
}

test('editor creates, edits, rejects, exports and reopens its pack', {timeout:90000}, async t => {
    await mkdir(output,{recursive:true});
    const url = await launchServer(t);
    const browser = await chromium.launch({executablePath:process.env.CHROMIUM_PATH || undefined,
        args:['--enable-unsafe-swiftshader']});
    t.after(() => browser.close());
    const page = await browser.newPage({viewport:{width:1440,height:1000},acceptDownloads:true});
    const errors = [];
    page.on('pageerror',e => errors.push(e.message));
    await page.goto(url);
    const press = (name) => page.getByRole('button',{name,exact:true}).click();
    await press('Create project');
    await press('Add cuboid');
    await press('Duplicate');
    await page.getByLabel('Translate Y',{exact:true}).fill('.65');
    await page.getByRole('button',{name:'Apply transform',exact:true}).click();
    await page.waitForFunction(() => document.querySelector('#status').textContent.includes('Edit applied'));
    await page.getByLabel('Rotate ° Z',{exact:true}).fill('45');
    await press('Apply transform');
    await page.waitForFunction(() => document.querySelector('#status').textContent.includes('exceeds'));
    await page.getByLabel('Bounds in block units Width',{exact:true}).fill('.2');
    await press('Apply project settings');
    assert.match(await page.locator('#status').textContent(),/exceeds/);
    await press('Six-face cube');
    await page.waitForFunction(() => document.querySelector('#status').textContent.includes('Six-face cube'));
    await press('Front');
    const box = await page.locator('#scene').boundingBox();
    await page.mouse.click(box.x+box.width/2,box.y+box.height/2);
    assert.equal(await page.locator('#side').inputValue(),'front');
    const pixels = await page.locator('#scene').evaluate(canvas => {
        const gl = canvas.getContext('webgl');
        const pixel = (x,y) => {
            const bytes = new Uint8Array(4);
            gl.readPixels(Math.round(canvas.width/2+x),Math.round(canvas.height/2+y),
                1,1,gl.RGBA,gl.UNSIGNED_BYTE,bytes);
            return [...bytes];
        };
        return [pixel(0,0),pixel(108,75),pixel(-108,75),pixel(-108,-75),pixel(108,-75)];
    });
    assert.ok(pixels[0][0]>90 && pixels[0][2]>70,'Expected textured front, got '+pixels[0]);
    assert.ok(pixels.slice(1,4).every(pixel => pixel[0]>pixels[4][0]+40),
        'Expected rotated and flipped asymmetric mark: '+JSON.stringify(pixels));
    await page.locator('#textureInput').setInputFiles(path.join(__dirname,'samples','rotated-shelf','textures','atlas.png'));
    await page.waitForFunction(() => document.querySelector('#status').textContent.includes('Texture imported'));
    await press('Add tag');
    await page.getByRole('textbox',{name:'Face tag',exact:true}).fill(' Custom: face / 手作り ');
    await page.getByLabel('Outward port').check();
    await page.getByLabel('Port name (optional)').fill('Front tool');
    await press('Apply face');
    await page.waitForFunction(() => document.querySelector('.tag.port')?.textContent.includes('Front tool'));
    const downloadPromise = page.waitForEvent('download');
    await press('Save / export ZIP');
    const download = await downloadPromise;
    const archive = path.join(output,'round-trip.zip');
    await download.saveAs(archive);
    const {validatePack} = await import('./validate.mjs');
    const pack = await validatePack(archive);
    assert.equal(pack.model.parts[0].faces[0].tags[0],' Custom: face / 手作り ');
    assert.equal(pack.model.textures.length,2);
    const fresh = await browser.newPage({viewport:{width:1440,height:1000}});
    await fresh.goto(url);
    await fresh.getByRole('button',{name:'Cancel',exact:true}).click();
    await fresh.locator('#zipInput').setInputFiles(archive);
    await fresh.waitForFunction(() => document.querySelector('#status').textContent.includes('Opened Six-face cube'));
    assert.equal(await fresh.getByRole('textbox',{name:'Face tag',exact:true}).inputValue(),' Custom: face / 手作り ');
    await press('Port machine');
    await page.waitForFunction(() => document.querySelector('#status').textContent.includes('Port machine'));
    await press('Perspective');
    const stage = await page.locator('#scene').boundingBox();
    await page.mouse.move(stage.x+stage.width/2,stage.y+stage.height/2);
    await page.mouse.down();
    await page.mouse.move(stage.x+stage.width/2-115,stage.y+stage.height/2+40,{steps:8});
    await page.mouse.up();
    await page.locator('#side').selectOption('top');
    await page.locator('.right').evaluate(panel => {panel.scrollTop = 0;});
    await page.screenshot({path:path.join(output,'port-machine.png')});
    await press('Rotated shelf');
    await page.waitForFunction(() => document.querySelector('#status').textContent.includes('Rotated shelf'));
    await page.locator('.right').evaluate(panel => {panel.scrollTop = 0;});
    await page.screenshot({path:path.join(output,'rotated-shelf.png')});
    const benchmark = await page.evaluate(async () => {
        const canvas = document.querySelector('#scene');
        const gl = canvas.getContext('webgl');
        const renderer = gl.getExtension('WEBGL_debug_renderer_info');
        const details = renderer ? gl.getParameter(renderer.UNMASKED_RENDERER_WEBGL) : gl.getParameter(gl.RENDERER);
        const samples = [];
        for (let i=0;i<80;i++) {
            await new Promise(requestAnimationFrame);
            const start = performance.now();
            canvas.dispatchEvent(new WheelEvent('wheel',{deltaY:i%2 ? 1 : -1,cancelable:true}));
            gl.readPixels(0,0,1,1,gl.RGBA,gl.UNSIGNED_BYTE,new Uint8Array(4));
            if (i>=20) samples.push(performance.now()-start);
        }
        samples.sort((a,b) => a-b);
        return {renderer:details,viewport:[canvas.width,canvas.height],parts:3,samples:samples.length,
            p50:samples[29],p95:samples[56],p99:samples[59]};
    });
    await writeFile(path.join(output,'benchmark.json'),JSON.stringify(benchmark,null,2));
    console.log(benchmark);
    assert.deepEqual(errors,[]);
});
