const vertexSource = `#version 300 es
precision highp float;
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 color;
uniform mat4 vp;
uniform vec3 eye;
uniform bool skyPass, cloudPass;
uniform mat3 skyBasis;
out vec4 vColor;
out vec3 vWorld;
out float vDistance;
out vec3 vNormal;
out vec3 vToEye;
void main() {
    if (skyPass) {
        vec2 corner = vec2(gl_VertexID == 1 ? 3.0 : -1.0,
                           gl_VertexID == 2 ? 3.0 : -1.0);
        gl_Position = vec4(corner, 0.0, 1.0);
        vColor = vec4(1.0);
        vWorld = vec3(0.0);
        vToEye = vec3(0.0);
        vNormal = skyBasis * vec3(corner, 1.0);
        vDistance = -2.0;
        return;
    }
    gl_Position = vp * vec4(position, 1.0);
    vColor = color; vWorld = position; vNormal = normal;
    vToEye = eye - position;
    vDistance = cloudPass ? -4.0 : length(vToEye);
}`;

function shader(gl, type, text) {
    const result = gl.createShader(type);
    gl.shaderSource(result, text);
    gl.compileShader(result);
    if (!gl.getShaderParameter(result, gl.COMPILE_STATUS))
        throw new Error(gl.getShaderInfoLog(result));
    return result;
}

// Native pitch is positive when looking down; both presentations face +Z at yaw zero.
function cameraMatrix(x, y, z, yaw, pitch, fov, aspect, far) {
    const sy = Math.sin(yaw), cy = Math.cos(yaw), sp = Math.sin(pitch), cp = Math.cos(pitch);
    const f = 1 / Math.tan(fov * Math.PI / 360), near = .07;
    const a = (far + near) / (far - near), b = -2 * far * near / (far - near);
    const r = [cy * f / aspect, 0, -sy * f / aspect];
    const u = [sy * sp * f, cp * f, cy * sp * f];
    const v = [sy * cp, -sp, cy * cp];
    const translate = (row) => -(row[0] * x + row[1] * y + row[2] * z);
    return new Float32Array([
        r[0], u[0], a*v[0], v[0], r[1], u[1], a*v[1], v[1],
        r[2], u[2], a*v[2], v[2], translate(r), translate(u), a*translate(v)+b, translate(v),
    ]);
}

function planes(matrix) {
    const result = [];
    for (let axis = 0; axis < 3; ++axis) {
        for (const sign of [1, -1]) {
            result.push([0, 4, 8, 12].map(i => matrix[i+3] + sign * matrix[i+axis]));
        }
    }
    return result;
}

function intersects(p, {min, max}) {
    return p.every(([a, b, c, d]) =>
        a*(a < 0 ? min[0] : max[0]) + b*(b < 0 ? min[1] : max[1]) +
        c*(c < 0 ? min[2] : max[2]) + d >= 0);
}

export async function createDisplay(canvas, settings) {
    const gl = canvas.getContext('webgl2', {alpha: false, antialias: true});
    if (!gl) throw new Error('WebGL 2 is unavailable in this browser.');
    const response = await fetch('./scene.frag');
    if (!response.ok) throw new Error('Could not load the Birch scene shader.');
    // Reuse the shipped lighting and fog. GLSL ES assigns fragment inputs by name.
    const fragmentSource = (await response.text())
        .replace('#version 450', '#version 300 es\nprecision highp float;\n#define BIRCH_WEBGL 1\n#define BIRCH_ATMOSPHERE 1')
        .replace(/layout\(location=\d+\) in /g, 'in ');
    const program = gl.createProgram();
    gl.attachShader(program, shader(gl, gl.VERTEX_SHADER, vertexSource));
    gl.attachShader(program, shader(gl, gl.FRAGMENT_SHADER, fragmentSource));
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(program));
    gl.useProgram(program);
    gl.enable(gl.DEPTH_TEST);
    gl.clearColor(0, 0, 0, 0);
    const vp = gl.getUniformLocation(program, 'vp'), eye = gl.getUniformLocation(program, 'eye');
    const skyPass = gl.getUniformLocation(program, 'skyPass');
    const cloudPass = gl.getUniformLocation(program, 'cloudPass');
    const atmosphere = ['atSun', 'atHorizon', 'atZenith', 'atKey', 'atAmbient'].map(
        name => gl.getUniformLocation(program, name));
    const skyBasis = gl.getUniformLocation(program, 'skyBasis');
    const skyVao = gl.createVertexArray();
    const columns = new Map(), distant = new Map(), actors = gl.createBuffer();
    const cloudVertices = gl.createBuffer();
    const stride = 40;
    function bind(buffer) {
        gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
        for (const [index, size, offset] of [[0, 3, 0], [1, 3, 12], [2, 4, 24]]) {
            gl.vertexAttribPointer(index, size, gl.FLOAT, false, stride, offset);
            gl.enableVertexAttribArray(index);
        }
    }
    const key = (x, z) => x + ',' + z;
    return {
        begin(x, z, count) {
            const buffer = gl.createBuffer();
            gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
            gl.bufferData(gl.ARRAY_BUFFER, count * stride, gl.STATIC_DRAW);
            columns.set(key(x, z), {buffer, count, bytes: 0, published: false, opaque: [], translucent: [],
                min: [Infinity, Infinity, Infinity], max: [-Infinity, -Infinity, -Infinity]});
        },
        upload(x, z, bytes, cx, cy, cz, half, translucent) {
            const column = columns.get(key(x, z));
            gl.bindBuffer(gl.ARRAY_BUFFER, column.buffer);
            gl.bufferSubData(gl.ARRAY_BUFFER, column.bytes, bytes);
            const ranges = translucent ? column.translucent : column.opaque;
            const first = column.bytes / stride, count = bytes.byteLength / stride;
            const last = ranges.at(-1);
            if (last && last[0] + last[1] === first) last[1] += count;
            else ranges.push([first, count]);
            column.bytes += bytes.byteLength;
            [cx, cy, cz].forEach((v, i) => {
                column.min[i] = Math.min(column.min[i], v - half);
                column.max[i] = Math.max(column.max[i], v + half);
            });
        },
        publish(x, z) {
            const column = columns.get(key(x, z));
            if (column.bytes !== column.count * stride) throw new Error('Incomplete terrain upload.');
            column.published = true;
        },
        remove(x, z) {
            const k = key(x, z), column = columns.get(k);
            if (column) gl.deleteBuffer(column.buffer);
            columns.delete(k);
        },
        uploadDistant(x, z, bytes, min, max) {
            const buffer = gl.createBuffer();
            gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
            gl.bufferData(gl.ARRAY_BUFFER, bytes, gl.STATIC_DRAW);
            distant.set(key(x, z), {buffer, min, max, ranges: new Uint32Array(128), used: 0});
        },
        distantRanges(x, z, ranges) {
            const patch = distant.get(key(x, z));
            patch.ranges.set(ranges);
            patch.used = ranges.length;
        },
        removeDistant(x, z) {
            const k = key(x, z), patch = distant.get(k);
            if (patch) gl.deleteBuffer(patch.buffer);
            distant.delete(k);
        },
        aspect() {
            return (settings.width || Math.max(1, canvas.clientWidth)) /
                   (settings.height || Math.max(1, canvas.clientHeight));
        },
        draw(figures, opaque, x, y, z, yaw, pitch, fov, submerged, sky, clouds) {
            canvas.classList.toggle('submerged', Boolean(submerged));
            const width = settings.width || Math.max(1, canvas.clientWidth), height = settings.height || Math.max(1, canvas.clientHeight);
            if (canvas.width !== width || canvas.height !== height) {
                canvas.width = width;
                canvas.height = height;
                gl.viewport(0, 0, width, height);
            }
            gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
            const aspect = width / height;
            const horizontal = Math.tan(fov * Math.PI / 360);
            const sy = Math.sin(yaw), cy = Math.cos(yaw), sp = Math.sin(pitch), cp = Math.cos(pitch);
            gl.uniform1i(skyPass, 1);
            for (let i = 0; i < atmosphere.length; ++i)
                gl.uniform4fv(atmosphere[i], sky, i * 4, 4);
            gl.uniformMatrix3fv(skyBasis, false, [
                cy * horizontal * aspect, 0, -sy * horizontal * aspect,
                sy * sp * horizontal, cp * horizontal, cy * sp * horizontal,
                sy * cp, -sp, cy * cp,
            ]);
            gl.disable(gl.DEPTH_TEST);
            gl.bindVertexArray(skyVao);
            gl.drawArrays(gl.TRIANGLES, 0, 3);
            gl.bindVertexArray(null);
            gl.uniform1i(skyPass, 0);
            if (clouds.byteLength) {
                gl.uniform1i(cloudPass, 1);
                gl.uniform3f(eye, x, y, z);
                gl.uniformMatrix4fv(vp, false, cameraMatrix(x, y, z, yaw, pitch, fov, aspect, 8192));
                bind(cloudVertices);
                gl.bufferData(gl.ARRAY_BUFFER, clouds, gl.STREAM_DRAW);
                gl.enable(gl.BLEND);
                gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
                gl.drawArrays(gl.TRIANGLES, 0, clouds.byteLength / stride);
                gl.disable(gl.BLEND);
                gl.uniform1i(cloudPass, 0);
            }
            gl.enable(gl.DEPTH_TEST);

            const matrix = cameraMatrix(x, y, z, yaw, pitch, fov, aspect, settings.distance);
            const frustum = planes(matrix);
            gl.uniformMatrix4fv(vp, false, matrix);
            gl.uniform3f(eye, x, y, z);
            for (const patch of distant.values()) {
                if (!patch.used || !intersects(frustum, patch)) continue;
                bind(patch.buffer);
                for (let i = 0; i < patch.used; i += 2)
                    gl.drawArrays(gl.TRIANGLES, patch.ranges[i], patch.ranges[i + 1]);
            }
            for (const column of columns.values()) {
                if (!column.published || !column.count || !intersects(frustum, column)) continue;
                bind(column.buffer);
                for (const [first, count] of column.opaque)
                    gl.drawArrays(gl.TRIANGLES, first, count);
            }
            if (figures.byteLength) {
                bind(actors);
                gl.bufferData(gl.ARRAY_BUFFER, figures, gl.STREAM_DRAW);
                if (opaque) gl.drawArrays(gl.TRIANGLES, 0, opaque);
            }
            gl.enable(gl.BLEND);
            gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
            gl.depthMask(false);
            for (const column of columns.values()) {
                if (!column.published || !column.translucent.length || !intersects(frustum, column)) continue;
                bind(column.buffer);
                for (const [first, count] of column.translucent)
                    gl.drawArrays(gl.TRIANGLES, first, count);
            }
            if (figures.byteLength / stride > opaque) {
                bind(actors);
                gl.drawArrays(gl.TRIANGLES, opaque, figures.byteLength / stride - opaque);
            }
            gl.depthMask(true);
            gl.disable(gl.BLEND);
        },
    };
}
