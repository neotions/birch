// Run with node tests/web_hud_smoke.mjs. No network or WebGL runtime required.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import vm from 'node:vm';

const handlers = new Map(), elements = new Map();
const element = id => {
    if (!elements.has(id)) elements.set(id, {
        hidden: false, textContent: '', querySelectorAll: () => [], addEventListener() {},
        attributes: {}, setAttribute(key, value) { this.attributes[key] = value; },
        removeAttribute(key) { delete this.attributes[key]; }, focus() {},
    });
    return elements.get(id);
};
const context = vm.createContext({
    URLSearchParams, location:{search:'', href:'http://localhost/'},
    navigator:{hardwareConcurrency:8},
    document:{
        getElementById:element,
        addEventListener(type, callback) { handlers.set(type, callback); },
    },
    window:{addEventListener(){}},
});
element('world').getContext = () => ({getExtension:() => null});
let controller = readFileSync(new URL('../web/play.js', import.meta.url), 'utf8');
controller = controller.replace(/^import[^\n]*\n/, '');
const project = readFileSync(new URL('../CMakeLists.txt', import.meta.url), 'utf8');
const version = 'Birch ' + project.match(/project\(birch VERSION ([\d.]+)/)[1] + ' Alpha';
element('version').textContent = version;
vm.runInContext(controller, context);
assert.equal(element('version').textContent, version);
vm.runInContext(`playing = true; previous = 300;
    hud(true, "Marigold", "Stage 5", 1, "X 1.0  Y 2.0  Z 3.0 m", "");`, context);
assert.equal(element('name').textContent, 'Marigold');
assert.equal(element('water-action').hidden, false);
assert.equal(element('coordinates').textContent, 'X 1.0  Y 2.0  Z 3.0 m');
handlers.get('keydown')({code:'F3', preventDefault(){}});
vm.runInContext(`previous = 600; hud(true, "Marigold", "Stage 6 Watered", 0,
    "X 1.0  Y 2.0  Z 3.0 m", "Frame 16.7 ms\\nGarden: fixed-point growth");`, context);
assert.match(element('diagnostics').textContent, /Frame 16.7 ms/);
assert.match(element('diagnostics').textContent, /Garden: fixed-point growth/);
assert.match(element('diagnostics').textContent, /adapter not disclosed/);
assert.equal(element('water-action').hidden, true);
handlers.get('keydown')({code:'F3', preventDefault(){}});
assert.equal(element('diagnostics').hidden, true);
element('show-fps').checked = false;
element('show-fps').onchange();
assert.equal(element('fps').hidden, true);
assert.equal(element('coordinates').hidden, false);
assert.equal(element('version').hidden, false);
const submitView = () => element('view-settings').onsubmit({preventDefault(){}});
const activeDistance = () => vm.runInContext('settings.distance', context);
const select = (id, value) => {
    element(id).value = value;
    element(id).onchange();
};
assert.equal(activeDistance(), 450);
for (const v of ['24','48','96','450','1024','2048','4096','8192']) {
    select('distance-choice', v);
    assert.equal(activeDistance(), Number(v));
    assert.match(element('distance-hint').textContent, new RegExp(v + ' m applied'));
    assert.equal(element('distance').disabled, true);
}
select('distance-choice', 'custom');
assert.equal(element('distance').disabled, false);
assert.equal(element('apply-custom').hidden, false);
for (const value of ['','23','8193','96.5','3e2','+24',' 96','96m']) {
    element('distance').value = value;
    submitView();
    assert.equal(activeDistance(), 8192);
    assert.equal(element('distance').attributes['aria-invalid'], 'true');
}
element('distance').value = '327';
submitView();
assert.equal(activeDistance(), 327);
assert.equal(element('distance').attributes['aria-invalid'], undefined);
select('fov-choice', '90');
assert.equal(vm.runInContext('fov', context), 90);
select('resolution-choice', '1920 x 1080');
assert.equal(vm.runInContext('settings.width', context), 1920);
assert.equal(vm.runInContext('settings.height', context), 1080);
select('target', '60');
assert.equal(vm.runInContext('settings.target', context), 60);
select('resolution-choice', 'auto');
assert.equal(vm.runInContext('settings.width', context), 0);
select('distance-choice', '450');
assert.equal(element('apply-custom').hidden, true);
const event = code => ({code, repeat:false, preventDefault() {}});
handlers.get('keydown')(event('KeyC'));
assert.equal(vm.runInContext("keys.has('KeyC')", context), true);
handlers.get('keyup')(event('KeyC'));
assert.equal(vm.runInContext("keys.has('KeyC')", context), false);
const keyDown = handlers.get('keydown');
keyDown(event('KeyE'));
assert.equal(vm.runInContext('water', context), false);
keyDown({...event('KeyF'), repeat:true});
assert.equal(vm.runInContext('water', context), false);
keyDown(event('KeyF'));
assert.equal(vm.runInContext('water', context), true);
assert.match(readFileSync(new URL('../web/index.html', import.meta.url), 'utf8'),
    /id="water-action" hidden><kbd>F<\/kbd> Water/);
console.log('Browser HUD, display dropdown, dive and interact input checks passed.');
