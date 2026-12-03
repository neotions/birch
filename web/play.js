import {createDisplay} from './graphics.js';

const el = id => document.getElementById(id);
const mini = new URLSearchParams(location.search).has('mini');
const canvas = el('world'), menu = el('menu'), start = el('start'), status = el('status');
el(mini ? 'mini' : 'full').setAttribute('aria-current', 'page');
if (mini) {
    document.title = 'Birch · Mini';
    el('description').textContent = 'Explore the crossroads garden, birch tree and Cove house across four chunks.';
}
const standalone = el('standalone');
standalone.href = location.href;
const settings = {width:0, target:0, distance:450};
for (const [id, key] of [['resolution','width'],['target','target'],['distance','distance']])
    el(id).onchange = () => { settings[key] = Number(el(id).value); };
el('show-fps').onchange = () => { el('fps').hidden = !el('show-fps').checked; };
const keys = new Set();
let engine, ready = false, playing = false, failed = false, recording = false, diagnostics = false;
let yaw = .45, pitch = .10, fov = 78, jump = false, water = false, reset = false, mark = false;
let previous, fps = 0, lastHud = 0;

function showError(message) {
    failed = true;
    if (document.pointerLockElement === canvas) document.exitPointerLock();
    menu.hidden = false;
    start.hidden = true;
    status.textContent = message;
}

function hud(isReady, columns, jobs, name, detail) {
    if (Boolean(isReady) !== ready) {
        ready = Boolean(isReady);
        start.disabled = !ready;
        el('trace').hidden = !ready;
        start.textContent = ready ? 'Play ' + (mini ? 'Mini' : 'World') : 'Preparing terrain…';
    }
    el('focus').hidden = !name || !playing;
    if (el('name').textContent !== name) el('name').textContent = name;
    if (el('detail').textContent !== detail) el('detail').textContent = detail;
    if (previous - lastHud > 250) {
        lastHud = previous;
        el('fps').textContent = Math.round(fps) + ' FPS';
        if (diagnostics) el('diagnostics').textContent = columns + ' columns · ' + jobs + ' queued · ' + fov + '°';
    }
}

function toggleTrace() {
    if (!engine._birch_trace(recording ? 0 : 1)) return;
    recording = !recording;
    el('recording').hidden = !recording;
    el('trace').textContent = recording ? 'Download trace' : 'Record trace';
    if (!recording) {
        const file = '/birch-trace.csv', bytes = engine.FS.readFile(file);
        const url = URL.createObjectURL(new Blob([bytes], {type: 'text/csv'}));
        const a = document.createElement('a');
        a.href = url;
        a.download = 'birch-' + (mini ? 'mini-' : 'world-') + Date.now() + '.csv';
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
    if (!playing) {
        if (ready) start.textContent = 'Resume';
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
const actions = new Set(['ShiftLeft','ShiftRight','KeyW','KeyA','KeyS','KeyD','Space','KeyE','KeyR','BracketLeft','BracketRight','F3','F6','F7']);
document.addEventListener('keydown', event => {
    if (!ready || failed || !actions.has(event.code) || (!playing && !(recording && event.code === 'F6'))) return;
    event.preventDefault();
    keys.add(event.code);
    if (event.repeat) return;
    switch (event.code) {
    case 'Space': jump = true; break;
    case 'KeyE': water = true; break;
    case 'KeyR': reset = true; break;
    case 'BracketLeft': fov = Math.max(55, fov - 3); break;
    case 'BracketRight': fov = Math.min(100, fov + 3); break;
    case 'F3': diagnostics = !diagnostics; el('diagnostics').hidden = !diagnostics; break;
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
            Number(keys.has('KeyW')) - Number(keys.has('KeyS')), yaw, pitch, fov, jump, water, reset, mark, keys.has('ShiftLeft') || keys.has('ShiftRight'))) return;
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
    start.textContent = 'Preparing terrain…';
    if (engine._birch_start(mini)) requestAnimationFrame(frame);
}
launch().catch(e => showError(e.message));
