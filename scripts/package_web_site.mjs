// Generate a standalone Sites Worker from the files emitted by birch_world_web.
// Serving the document through the Worker lets it set the isolation headers
// needed by the engine's two native terrain threads, including on worker scripts.
import {mkdir, readFile, writeFile} from 'node:fs/promises';
import path from 'node:path';

const [game, dist] = process.argv.slice(2);
if (!game || !dist) throw new Error('Usage: node package_web_site.mjs GAME_DIRECTORY DIST_DIRECTORY');
const types = {
    'index.html': 'text/html; charset=utf-8',
    'game.css': 'text/css; charset=utf-8',
    'atkinson-hyperlegible-next.ttf': 'font/ttf',
    'AtkinsonHyperlegibleNext.txt': 'text/plain; charset=utf-8',
    'play.js': 'text/javascript; charset=utf-8',
    'graphics.js': 'text/javascript; charset=utf-8',
    'birch.js': 'text/javascript; charset=utf-8',
    'birch.wasm': 'application/wasm',
    'scene.frag': 'text/plain; charset=utf-8',
    'Jolt.txt': 'text/plain; charset=utf-8',
    'WebRuntimeNotices.txt': 'text/plain; charset=utf-8',
    'LICENSE': 'text/plain; charset=utf-8',
};
const assets = {};
for (const [name, type] of Object.entries(types)) {
    const bytes = await readFile(path.join(game, name));
    const binary = type === 'application/wasm' || type === 'font/ttf';
    assets['/' + name] = [type, binary, bytes.toString(binary ? 'base64' : 'utf8')];
}

function serve(request) {
    const pathname = new URL(request.url).pathname;
    const asset = assets[pathname === '/' ? '/index.html' : pathname];
    const headers = {
        'Cross-Origin-Opener-Policy': 'same-origin',
        'Cross-Origin-Embedder-Policy': 'require-corp',
        'Cross-Origin-Resource-Policy': 'same-origin',
        'X-Content-Type-Options': 'nosniff',
        'Cache-Control': 'private, no-cache',
    };
    if (!asset) return new Response('Not found', {status: 404, headers});
    if (request.method !== 'GET' && request.method !== 'HEAD')
        return new Response(null, {status: 405, headers: {...headers, Allow: 'GET, HEAD'}});
    const [type, binary, text] = asset;
    let body = null;
    if (request.method === 'GET') {
        body = binary ? Uint8Array.from(atob(text), c => c.charCodeAt(0)) : text;
    }
    return new Response(body, {headers: {...headers, 'Content-Type': type}});
}

const server = path.join(dist, 'server');
await mkdir(server, {recursive: true});
await writeFile(path.join(server, 'index.js'),
    'const assets = ' + JSON.stringify(assets) + ';\n' + serve.toString() + '\nexport default {fetch: serve};\n');
