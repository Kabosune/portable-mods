// SPDX-License-Identifier: GPL-3.0-only
// Draws what page.c works out, and reads mouse and keyboard. Z is up.
'use strict';

const KEYS = { KeyW: 1, ArrowUp: 1, KeyS: 2, ArrowDown: 2, KeyA: 4, ArrowLeft: 4, KeyD: 8, ArrowRight: 8, Space: 32, KeyE: 64, KeyC: 128 };
const FIRE = 16;
const MODES = ['off', 'on foot', 'on a web', 'flying', 'skidding'];

const canvas = document.getElementById('view');
const hud = document.getElementById('hud');
const message = document.getElementById('message');

const VERTEX = `#version 300 es
in vec3 at; in vec3 normal;
uniform mat4 seen; uniform vec3 center, ax, ay, az;
out vec3 world; out vec3 n;
void main() {
  world = center + ax * at.x + ay * at.y + az * at.z;
  n = normalize(ax * normal.x / dot(ax, ax) + ay * normal.y / dot(ay, ay) + az * normal.z / dot(az, az));
  gl_Position = seen * vec4(world, 1.0);
}`;
const FRAGMENT = `#version 300 es
precision highp float;
in vec3 world; in vec3 n;
uniform vec3 color, eye; uniform float kind;
out vec4 result;
float grid(vec2 p, vec2 size, float width) {
  vec2 d = abs(fract(p / size) - 0.5) * size, w = fwidth(p);
  vec2 l = smoothstep(size * 0.5 - width - w, size * 0.5 - width + w, d);
  return max(l.x, l.y) * clamp(1.0 - max(w.x / size.x, w.y / size.y) * 2.0, 0.0, 1.0);
}
void main() {
  vec3 c = color;
  if (kind < 2.5) c *= 0.62 + 0.38 * max(dot(n, normalize(vec3(0.4, -0.5, 0.8))), 0.0);
  if (kind < 0.5) c *= 1.0 + 0.35 * grid(world.xy, vec2(4.0), 0.06);
  else if (kind < 1.5 && abs(n.z) < 0.5) c *= 1.0 - 0.35 * grid(vec2(abs(n.x) > 0.5 ? world.y : world.x, world.z), vec2(4.0), 0.45);
  float fog = 1.0 - exp(-distance(world, eye) / 260.0);
  result = vec4(kind > 2.5 ? c : mix(c, vec3(0.66, 0.77, 0.88), fog), 1.0);
}`;

function fail(text) {
  message.textContent = text;
  message.hidden = false;
}

function program(gl) {
  const p = gl.createProgram();
  for (const [type, source] of [[gl.VERTEX_SHADER, VERTEX], [gl.FRAGMENT_SHADER, FRAGMENT]]) {
    const s = gl.createShader(type);
    gl.shaderSource(s, source);
    gl.compileShader(s);
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
    gl.attachShader(p, s);
  }
  gl.linkProgram(p);
  if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p));
  return p;
}

function cube() { // corners from -0.5 to 0.5: place and normal
  const out = [];
  for (let axis = 0; axis < 3; axis++) {
    for (const side of [-0.5, 0.5]) {
      for (const [a, b] of [[-0.5, -0.5], [0.5, -0.5], [0.5, 0.5], [-0.5, -0.5], [0.5, 0.5], [-0.5, 0.5]]) {
        const p = [0, 0, 0], n = [0, 0, 0];
        p[axis] = side; p[(axis + 1) % 3] = a; p[(axis + 2) % 3] = b; n[axis] = side * 2;
        out.push(...p, ...n);
      }
    }
  }
  return new Float32Array(out);
}

const add = (a, b, k = 1) => [a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k];
const mul = (a, k) => [a[0] * k, a[1] * k, a[2] * k];
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const unit = (a) => mul(a, 1 / (Math.hypot(...a) || 1));

function camera(eye, f, u, fov, aspect) { // column-major projection * view
  const r = unit(cross(f, u)), up = cross(r, f), t = 1 / Math.tan(fov / 2), near = 0.08, far = 1500;
  const a = (far + near) / (near - far), b = 2 * far * near / (near - far), x = -dot(r, eye), y = -dot(up, eye), z = dot(f, eye);
  const sx = t / aspect;
  return new Float32Array([
    sx * r[0], t * up[0], -a * f[0], f[0], sx * r[1], t * up[1], -a * f[1], f[1],
    sx * r[2], t * up[2], -a * f[2], f[2], sx * x, t * y, a * z + b, -z]);
}

async function start() {
  const gl = canvas.getContext('webgl2', { antialias: true });
  if (!gl) return fail('This page needs WebGL 2, which this browser does not offer.');
  const { instance } = await WebAssembly.instantiate(await (await fetch('web_swing.wasm')).arrayBuffer(), {});
  const c = instance.exports;
  if (c._initialize) c._initialize();
  c.page_reset();

  const p = program(gl), at = {};
  for (const name of ['seen', 'center', 'ax', 'ay', 'az', 'color', 'eye', 'kind']) at[name] = gl.getUniformLocation(p, name);
  gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
  gl.bufferData(gl.ARRAY_BUFFER, cube(), gl.STATIC_DRAW);
  ['at', 'normal'].forEach((name, i) => {
    const l = gl.getAttribLocation(p, name);
    gl.enableVertexAttribArray(l);
    gl.vertexAttribPointer(l, 3, gl.FLOAT, false, 24, i * 12);
  });
  gl.useProgram(p);
  gl.enable(gl.DEPTH_TEST);

  const box = (center, ax, ay, az, color, kind) => {
    gl.uniform3fv(at.center, center); gl.uniform3fv(at.ax, ax); gl.uniform3fv(at.ay, ay); gl.uniform3fv(at.az, az);
    gl.uniform3fv(at.color, color); gl.uniform1f(at.kind, kind);
    gl.drawArrays(gl.TRIANGLES, 0, 36);
  };
  const line = (a, b, width, color) => { // a long thin box
    const d = add(b, a, -1), side = unit(cross(d, Math.abs(d[2]) > 0.9 * Math.hypot(...d) ? [1, 0, 0] : [0, 0, 1]));
    box(add(a, d, 0.5), d, mul(side, width), mul(unit(cross(side, d)), width), color, 3);
  };

  // ---- input ----
  let keys = 0, look = [0, 0], reset = false;
  const locked = () => document.pointerLockElement === canvas;
  addEventListener('keydown', (e) => {
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    if (e.code === 'KeyR') reset = true;
    if (KEYS[e.code]) { keys |= KEYS[e.code]; e.preventDefault(); }
  });
  addEventListener('keyup', (e) => { keys &= ~(KEYS[e.code] || 0); });
  addEventListener('blur', () => { keys = 0; });
  canvas.addEventListener('mousedown', (e) => {
    if (e.button !== 0) return;
    keys |= FIRE;
    if (!locked() && canvas.requestPointerLock) {
      const asked = canvas.requestPointerLock();
      if (asked && asked.catch) asked.catch(() => {}); // refused: looking still works while the button is down
    }
  });
  addEventListener('mouseup', (e) => { if (e.button === 0) keys &= ~FIRE; });
  addEventListener('mousemove', (e) => {
    if (!locked() && !(keys & FIRE)) return;
    look[0] += e.movementX; look[1] -= e.movementY;
  });

  // ---- a frame ----
  let last = 0;
  const frame = (now) => {
    const dt = last ? (now - last) / 1000 : 0;
    last = now;
    if (reset) { c.page_reset(); reset = false; }
    c.page_step(dt, look[0] * 0.0022, look[1] * 0.0022, keys);
    look = [0, 0];

    const v = new Float32Array(c.memory.buffer, c.page_view(), 35);
    const three = (i) => [v[i], v[i + 1], v[i + 2]];
    const eye = three(0), pos = three(10), face = three(13), up = three(16);
    const w = Math.round(canvas.clientWidth * devicePixelRatio), h = Math.round(canvas.clientHeight * devicePixelRatio);
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
    gl.viewport(0, 0, w, h);
    gl.clearColor(0.66, 0.77, 0.88, 1);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    gl.uniformMatrix4fv(at.seen, false, camera(eye, three(3), three(6), v[9], w / Math.max(h, 1)));
    gl.uniform3fv(at.eye, eye);

    const n = c.page_box_count(), b = new Float32Array(c.memory.buffer, c.page_boxes(), n * 10);
    for (let i = 0; i < n * 10; i += 10) {
      const size = [b[i + 3] - b[i], b[i + 4] - b[i + 1], b[i + 5] - b[i + 2]];
      box([b[i] + size[0] / 2, b[i + 1] + size[1] / 2, b[i + 2] + size[2] / 2], [size[0], 0, 0], [0, size[1], 0], [0, 0, size[2]],
        [b[i + 6], b[i + 7], b[i + 8]], b[i + 9]);
    }
    // the player: legs, body, head; they lean around the middle, 1 m above the feet
    const side = unit(cross(face, up)), mid = add(pos, [0, 0, 1]), red = [0.80, 0.20, 0.22], blue = [0.18, 0.28, 0.60];
    box(add(mid, up, -0.55), mul(side, 0.34), mul(face, 0.24), mul(up, 0.9), blue, 2);
    box(add(mid, up, 0.2), mul(side, 0.46), mul(face, 0.28), mul(up, 0.6), red, 2);
    box(add(mid, up, 0.66), mul(side, 0.24), mul(face, 0.24), mul(up, 0.26), red, 2);
    if (v[19]) {
      const hand = add(three(20), side, 0.2);
      line(add(add(mid, up, 0.4), side, 0.2), hand, 0.1, red);
      line(hand, three(23), 0.035, [1, 1, 1]);
    }
    if (v[26]) {
      const a = three(27), size = 0.02 * Math.hypot(...add(a, eye, -1));
      box(a, [size, 0, 0], [0, size, 0], [0, 0, size], [1, 0.85, 0.2], 3);
    }
    hud.textContent = `${MODES[v[30]]}   ${v[31].toFixed(1)} m/s   ${v[32].toFixed(0)} m up   swing camera ${v[34] ? 'on' : 'off'}`;
    window.webSwing = { mode: MODES[v[30]], speed: v[31], pos, web: v[19] ? three(23) : null, aim: !!v[26] }; // for looking in from the console
    requestAnimationFrame(frame);
  };
  requestAnimationFrame(frame);
}

start().catch((e) => { fail('The page could not start: ' + e.message); console.error(e); });
