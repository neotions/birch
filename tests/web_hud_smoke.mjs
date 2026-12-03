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
vm.runInContext(controller, context);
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
const submitView = () => element('view-settings').onsubmit({preventDefault(){}});
const activeDistance = () => vm.runInContext('settings.distance', context);
const select = (id, value) => {
    element(id).value = value;
    element(id).onchange();
};
assert.equal(activeDistance(), 450);
for (const v of ['24','48','96','450','1024','2048']) {
    select('distance-choice', v);
    assert.equal(activeDistance(), Number(v));
    assert.match(element('distance-hint').textContent, new RegExp(v + ' m applied'));
    assert.equal(element('distance').disabled, true);
}
select('distance-choice', 'custom');
assert.equal(element('distance').disabled, false);
assert.equal(element('apply-custom').hidden, false);
for (const value of ['','23','2049','96.5','3e2','+24',' 96','96m']) {
    element('distance').value = value;
    submitView();
    assert.equal(activeDistance(), 2048);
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
console.log('Browser HUD and display dropdown contracts passed.');
