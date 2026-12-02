const vertexSource = `#version 300 es
precision highp float;
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 color;
uniform mat4 vp;
uniform vec3 eye;
out vec4 vColor;
out vec3 vWorld;
out float vDistance;
out vec3 vNormal;
void main() {
    gl_Position = vp * vec4(position, 1.0);
    vColor = color; vWorld = position; vNormal = normal;
    vDistance = distance(position, eye);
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
    const gl = canvas.getContext('webgl2', {alpha: true, antialias: false});
    if (!gl) throw new Error('WebGL 2 is unavailable in this browser.');
    const response = await fetch('./scene.frag');
    if (!response.ok) throw new Error('Could not load the Birch scene shader.');
    // Reuse the shipped lighting and fog. GLSL ES assigns fragment inputs by name.
    const fragmentSource = (await response.text())
        .replace('#version 450', '#version 300 es\nprecision highp float;')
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
    const columns = new Map(), actors = gl.createBuffer();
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
            columns.set(key(x, z), {buffer, count, bytes: 0, published: false,
                min: [Infinity, Infinity, Infinity], max: [-Infinity, -Infinity, -Infinity]});
        },
        upload(x, z, bytes, cx, cy, cz, half) {
            const column = columns.get(key(x, z));
            gl.bindBuffer(gl.ARRAY_BUFFER, column.buffer);
            gl.bufferSubData(gl.ARRAY_BUFFER, column.bytes, bytes);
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
        draw(figures, x, y, z, yaw, pitch, fov) {
            const width = settings.width || Math.max(1, canvas.clientWidth), height = Math.max(1, Math.round(width * canvas.clientHeight / Math.max(1, canvas.clientWidth)));
            if (canvas.width !== width || canvas.height !== height) {
                canvas.width = width;
                canvas.height = height;
                gl.viewport(0, 0, width, height);
            }
            gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
            const matrix = cameraMatrix(x, y, z, yaw, pitch, fov, width / height, settings.distance);
            const frustum = planes(matrix);
            gl.uniformMatrix4fv(vp, false, matrix);
            gl.uniform3f(eye, x, y, z);
            for (const column of columns.values()) {
                if (!column.published || !column.count || !intersects(frustum, column)) continue;
                bind(column.buffer);
                gl.drawArrays(gl.TRIANGLES, 0, column.count);
            }
            if (figures.byteLength) {
                bind(actors);
                gl.bufferData(gl.ARRAY_BUFFER, figures, gl.STREAM_DRAW);
                gl.drawArrays(gl.TRIANGLES, 0, figures.byteLength / stride);
            }
        },
    };
}
