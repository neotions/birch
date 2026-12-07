import {createDisplay} from './graphics.js';

const el = id => document.getElementById(id);
const query = new URLSearchParams(location.search);
const mode = query.has('mini') ? 'mini' : query.has('xtreme') ? 'xtreme' : query.has('world') ? 'full' : null;
const modeNames = {full:'Peaceful Realm', xtreme:'XTREME Mode', mini:'Mini'};
const canvas = el('world'), menu = el('menu'), start = el('start'), status = el('status');
if (mode) {
    el(mode).setAttribute('aria-current','page');
    menu.dataset.screen = 'world';
    el('title').textContent = modeNames[mode];
    el('description').textContent = {full:'Follow the roads from the crossroads.', mini:'Explore the crossroads garden and Cove house.', xtreme:'Explore amplified terrain across 65,536 x 65,536 x 512 voxels.'}[mode];
}
const versionLabel = el('version'), version = versionLabel.textContent;
if (mode) versionLabel.textContent = modeNames[mode] + ' | ' + version;
document.title = version + ' \u00b7 ' + (mode ? modeNames[mode] : 'World');
const standalone = el('standalone');
standalone.href = location.href;
const settings = {width:0, height:0, target:0, distance:450};
el('target').onchange = () => { settings.target = Number(el('target').value); };
const minDistance = 24, maxDistance = 8192;
const distance = el('distance'), distanceHint = el('distance-hint');
function updateDistanceHint() {
    distanceHint.textContent = minDistance + '–' + maxDistance + ' m · ' +
        settings.distance + ' m applied. ' + (mode === 'mini'
            ? 'Mini stays four columns.' : 'Distant terrain only; collision stays nearby.');
}
updateDistanceHint();
el('show-fps').onchange = () => { el('fps').hidden = !el('show-fps').checked; };
const keys = new Set();
let engine, ready = false, playing = false, failed = false, recording = false, diagnostics = false;
let yaw = .45, pitch = .10, fov = 78, jump = false, water = false, reset = false, mark = false;
let previous, fps = 0, lastHud = 0, hardware = '';
const title = el('name'), detailLabel = el('detail'), waterAction = el('water-action');
const coordinateLabel = el('coordinates'), diagnosticLabel = el('diagnostics');

function browserHardware() {
    // Browsers may conceal adapter and system details. Do not infer VRAM.
    const gl = canvas.getContext('webgl2');
    const debug = gl?.getExtension('WEBGL_debug_renderer_info');
    const adapter = debug && gl.getParameter(debug.UNMASKED_RENDERER_WEBGL);
    const cpu = navigator.hardwareConcurrency;
    const ram = navigator.deviceMemory;
    return 'WebGL 2 | ' + (adapter || 'adapter not disclosed') + '\n' +
        (cpu > 0 ? cpu + ' logical CPU reported' : 'CPU count not disclosed') + ' | ' +
        (ram > 0 ? '~' + ram + ' GiB device RAM reported' : 'device RAM not disclosed');
}

const resolutionChoice = el('resolution-choice'), distanceChoice = el('distance-choice'),
    fovChoice = el('fov-choice');
const widthField = el('width'), heightField = el('height'), fovField = el('fov');
const custom = [
    [resolutionChoice, el('resolution-custom'), [widthField, heightField]],
    [distanceChoice, el('distance-custom'), [distance]],
    [fovChoice, el('fov-custom'), [fovField]],
];
function revealCustom() {
    let any = false;
    for (const [choice, box, fields] of custom) {
        const active = choice.value === 'custom';
        box.hidden = !active;
        for (const field of fields) field.disabled = !active;
        any ||= active;
    }
    el('apply-custom').hidden = !any;
}

function applyPreset(which) {
    status.textContent = '';
    const value = which.value;
    revealCustom();
    if (value === 'custom') {
        custom.find(([choice]) => which === choice)?.[2][0].focus();
        return;
    }
    if (which === resolutionChoice) {
        if (value === 'auto') {
            settings.width = settings.height = 0;
        } else {
            [settings.width, settings.height] = value.split(' x ').map(Number);
            widthField.value = settings.width;
            heightField.value = settings.height;
        }
    } else if (which === distanceChoice) {
        settings.distance = Number(value);
        distance.value = settings.distance;
        distance.removeAttribute('aria-invalid');
        updateDistanceHint();
    } else {
        fov = Number(value);
        fovField.value = fov;
    }
}
for (const [choice] of custom) choice.onchange = () => applyPreset(choice);
function syncFovChoice() {
    fovField.value = fov;
    fovChoice.value = [65, 78, 90, 100].includes(fov) ? String(fov) : 'custom';
    revealCustom();
}
widthField.value = canvas.clientWidth || 1280;
heightField.value = canvas.clientHeight || 800;
el('view-settings').onsubmit = e => {
    e.preventDefault();
    if (distanceChoice.value === 'custom') {
        const metres = /^[0-9]+$/.test(distance.value) ? Number(distance.value) : NaN;
        if (!Number.isInteger(metres) || metres < minDistance || metres > maxDistance) {
            status.textContent = 'Enter a whole render distance from ' + minDistance + ' to ' + maxDistance + ' m.';
            distance.setAttribute('aria-invalid', 'true');
            distance.focus();
            return;
        }
        distance.removeAttribute('aria-invalid');
        settings.distance = metres;
        updateDistanceHint();
    }
    if (resolutionChoice.value === 'custom') {
        settings.width = widthField.valueAsNumber;
        settings.height = heightField.valueAsNumber;
    }
    if (fovChoice.value === 'custom') fov = fovField.valueAsNumber;
    status.textContent = 'View settings applied.';
};
distance.oninput = () => { distance.removeAttribute('aria-invalid'); };
el('marker').onclick = () => { mark = recording; };

function showError(message) {
    failed = true;
    if (document.pointerLockElement === canvas) document.exitPointerLock();
    menu.hidden = false;
    start.hidden = true;
    status.textContent = message;
}

function hud(isReady, name, detail, canWater, coordinates, runtime) {
    if (Boolean(isReady) !== ready) {
        ready = Boolean(isReady);
        start.disabled = !ready;
        el('trace').disabled = !ready;
        start.textContent = ready ? 'Play ' + modeNames[mode] : 'Preparing terrain.';
    }
    el('focus').hidden = !name || !playing;
    if (title.textContent !== name) title.textContent = name;
    if (detailLabel.textContent !== detail) detailLabel.textContent = detail;
    detailLabel.hidden = !detail;
    waterAction.hidden = !canWater;
    coordinateLabel.hidden = !coordinates;
    if (previous - lastHud > 250) {
        lastHud = previous;
        el('fps').textContent = Math.round(fps) + ' FPS';
        if (coordinates) coordinateLabel.textContent = coordinates;
        if (diagnostics) diagnosticLabel.textContent = runtime ? runtime + '\n\n' + hardware : hardware;
    }
}

function toggleTrace() {
    if (!engine._birch_trace(recording ? 0 : 1)) return;
    recording = !recording;
    el('recording').hidden = !recording;
    el('marker').disabled = !recording;
    el('trace').textContent = recording ? 'Stop and download CSV' : 'Record CSV trace';
    if (!recording) {
        const file = '/birch-trace.csv', bytes = engine.FS.readFile(file);
        const url = URL.createObjectURL(new Blob([bytes], {type: 'text/csv'}));
        const a = document.createElement('a');
        a.href = url;
        a.download = 'birch-' + (mode + '-') + Date.now() + '.csv';
        a.click();
        setTimeout(() => URL.revokeObjectURL(url), 60000);
        engine.FS.unlink(file);
        mark = false;
    }
}
el('trace').addEventListener('click', toggleTrace);
window.addEventListener('beforeunload', event => {
    if (recording) { event.preventDefault(); event.returnValue = ''; }
});

document.addEventListener('pointerlockchange', () => {
    playing = document.pointerLockElement === canvas;
    menu.hidden = playing;
    el('reticle').hidden = !playing;
    diagnosticLabel.hidden = !playing || !diagnostics;
    if (!playing) {
        if (ready && !failed) {
            el('title').textContent = 'Paused';
            el('description').textContent = modeNames[mode];
            start.textContent = 'Resume';
            start.focus({preventScroll:true});
        }
        el('focus').hidden = true;
        keys.clear();
        jump = water = false;
    }
    previous = undefined;
});
const lockFailure = () => {
    status.textContent = 'Mouse capture was blocked. Click Play again or open the demo in a new tab.';
    standalone.hidden = false;
};
document.addEventListener('pointerlockerror', lockFailure);
start.addEventListener('click', async () => {
    try { status.textContent = ''; await canvas.requestPointerLock(); }
    catch { lockFailure(); }
});
document.addEventListener('mousemove', event => {
    if (!playing) return;
    yaw += event.movementX * .0024;
    pitch = Math.min(1.45, Math.max(-1.45, pitch + event.movementY * .0024));
});
const actions = new Set(['ShiftLeft','ShiftRight','KeyW','KeyA','KeyS','KeyD','Space','KeyC','KeyF','KeyR','BracketLeft','BracketRight','F3','F6','F7']);
document.addEventListener('keydown', event => {
    if (!ready || failed || !actions.has(event.code) || (!playing && !(recording && event.code === 'F6'))) return;
    event.preventDefault();
    keys.add(event.code);
    if (event.repeat) return;
    switch (event.code) {
    case 'Space': jump = true; break;
    case 'KeyF': water = true; break;
    case 'KeyR': reset = true; break;
    case 'BracketLeft': fov = Math.max(55, fov - 3); syncFovChoice(); break;
    case 'BracketRight': fov = Math.min(100, fov + 3); syncFovChoice(); break;
    case 'F3':
        diagnostics = !diagnostics;
        if (diagnostics && !hardware) hardware = browserHardware();
        diagnosticLabel.hidden = !diagnostics;
        break;
    case 'F6': toggleTrace(); break;
    case 'F7': mark = recording; break;
    }
});
document.addEventListener('keyup', event => keys.delete(event.code));
document.addEventListener('visibilitychange', () => {
    previous = undefined;
    keys.clear();
    if (document.hidden && playing) document.exitPointerLock();
});
canvas.addEventListener('webglcontextlost', event => {
    event.preventDefault();
    showError('The graphics context was lost. Reload the page to reopen Birch.');
});

function frame(now) {
    if (failed) return;
    const ms = previous === undefined ? 0 : now - previous;
    if (settings.target && previous !== undefined && ms + .5 < 1000/settings.target) {
        requestAnimationFrame(frame);
        return;
    }
    previous = now;
    if (ms > 0) fps = fps ? fps*.94 + .06*1000/ms : 1000/ms;
    try {
        if (!engine._birch_frame(ms, playing, Number(keys.has('KeyD')) - Number(keys.has('KeyA')),
            Number(keys.has('KeyW')) - Number(keys.has('KeyS')), yaw, pitch, fov, jump, water, reset, mark, keys.has('ShiftLeft') || keys.has('ShiftRight'), diagnostics && playing, settings.distance,
            Number(keys.has('Space')) - Number(keys.has('KeyC')), el('day-night').checked ? 1 : 0)) return;
    } catch (e) { showError('Birch stopped. ' + e.message); return; }
    jump = water = reset = mark = false;
    requestAnimationFrame(frame);
}

async function launch() {
    if (!crossOriginIsolated || typeof SharedArrayBuffer === 'undefined') {
        standalone.hidden = window === window.top;
        throw new Error('Birch needs an isolated browser tab to run its terrain workers. ' +
            (window !== window.top ? 'Open the demo in its own tab.' : 'Check the hosting isolation headers and reload.'));
    }
    const [display, {default: createBirch}] = await Promise.all([createDisplay(canvas,settings), import('./birch.js')]);
    engine = await createBirch({onAbort: reason => showError('Birch stopped. ' + reason)});
    engine.display = display;
    engine.hud = hud;
    engine.showError = showError;
    start.textContent = 'Preparing terrain.';
    if (engine._birch_start({mini:1,full:0,xtreme:2}[mode])) requestAnimationFrame(frame);
}
if (mode) launch().catch(e => showError(e.message));
