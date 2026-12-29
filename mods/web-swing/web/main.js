// SPDX-License-Identifier: GPL-3.0-only
// Draws and plays what page.c works out, and reads mouse, keyboard and controller. Z is up.
'use strict';

const KEYS = { KeyW: 1, ArrowUp: 1, KeyS: 2, ArrowDown: 2, KeyA: 4, ArrowLeft: 4, KeyD: 8, ArrowRight: 8, Space: 32, KeyE: 64, F8: 64, KeyC: 128, F7: 128 };
const FIRE = 16;
const MODES = ['off', 'on foot', 'on a web', 'flying', 'skidding'];

// g_view in page.c: name, how many floats
const VIEW = {};
let viewSize = 0;
for (const [name, n] of [['eye', 3], ['fwd', 3], ['up', 3], ['fov', 1], ['pos', 3], ['webOn', 1], ['webTo', 3], ['aimOk', 1], ['shadow', 3], ['shadowSize', 1],
  ['mode', 1], ['speed', 1], ['height', 1], ['events', 1], ['camOn', 1], ['clip', 1], ['clipTime', 1], ['release', 1], ['bodyParts', 1], ['parts', 1], ['marks', 1], ['puffs', 1],
  ['padOn', 1], ['padUsed', 1], ['padUnplugged', 1], ['padMenu', 1], ['padNav', 1], ['padConfirm', 1], ['padCancel', 1]]) {
  VIEW[name] = [viewSize, n];
  viewSize += n;
}

// The settings, in the order of SET_... in page.c. Numbers: default, lowest, highest, step, unit, how much is a factor of 1.
const SETTINGS = [
  { name: 'Size of the world', number: [100, 25, 200, 5, '%', 100], group: 'Swing' },
  { name: 'Web range', number: [100, 25, 300, 5, '%', 100] },
  { name: 'Swing strength', number: [100, 25, 300, 5, '%', 100] },
  { name: 'Gravity', number: [100, 25, 200, 5, '%', 100] },
  { name: 'Wait between webs', number: [15, 0, 50, 1, 's', 15], show: (v) => (v / 10).toFixed(1) + ' s' },
  { name: 'Top speed', number: [100, 25, 575, 5, 'm/s', 100], group: 'Speed', show: (v) => (v >= 575 ? 'no limit' : Math.round(v * 0.21) + ' m/s') },
  { name: 'Acceleration', number: [100, 25, 500, 5, '%', 100] },
  { name: 'Air resistance', number: [0, 0, 100, 1, '%', 100], show: (v) => (v ? v + ' %' : 'none') },
  { name: 'Speed kept above the top', number: [0, 0, 100, 5, '%', 100], show: (v) => (v ? v + ' %' : 'none') },
  { name: 'Swing camera', toggle: 1, group: 'Camera' },
  { name: 'Swing camera strength', number: [100, 10, 200, 10, '%', 100] },
  { name: 'Sound volume', number: [100, 0, 200, 10, '%', 100], group: 'Sound' },
  { name: 'Webs', toggle: 1, group: 'Picture' },
  { name: 'Aim marker', toggle: 1 },
  { name: 'Dust', toggle: 1 },
  { name: 'Cuffs on the wrists', toggle: 0 },
  { name: 'Animations', choice: ['Off', 'Full', 'Minimal', 'Classic'], start: 1 },
  { name: 'Look speed', number: [100, 20, 300, 10, '%', 100], group: 'Mouse and controller' },
  { name: 'Look up and down reversed', toggle: 0 },
];
const PRESETS = { // every setting of the swing, so Classic is exactly 0.1.1; core/test_web_swing_speed.c measures the same numbers
  Classic: {},
  Fast: { 'Web range': 120, 'Wait between webs': 10, 'Top speed': 170, 'Acceleration': 150, 'Speed kept above the top': 50 },
  Blazing: { 'Web range': 150, 'Gravity': 130, 'Wait between webs': 6, 'Top speed': 300, 'Acceleration': 200, 'Air resistance': 3, 'Speed kept above the top': 70 },
};
const TUNED = 9; // the first settings, which a preset sets
const STORE = 'web-swing-settings';

const $ = (id) => document.getElementById(id);
const canvas = $('view'), hud = $('hud'), message = $('message'), panel = $('settings'), toast = $('toast');

// ---- shaders ----
const LIGHT = `
const vec3 SKY = vec3(0.66, 0.77, 0.88);
vec3 misty(vec3 c, vec3 world, vec3 eye) { return mix(c, SKY, 1.0 - exp(-distance(world, eye) / 260.0)); }
float sun(vec3 n) { return max(dot(n, normalize(vec3(0.4, -0.5, 0.8))), 0.0); }`;
const BOX_VERTEX = `#version 300 es
in vec3 at; in vec3 normal;
uniform mat4 seen; uniform vec3 low, size;
out vec3 world; out vec3 n;
void main() {
  world = low + size * (at + 0.5);
  n = normal;
  gl_Position = seen * vec4(world, 1.0);
}`;
const BOX_FRAGMENT = `#version 300 es
precision highp float;
in vec3 world; in vec3 n;
uniform vec3 color, eye; uniform float kind;
out vec4 result;${LIGHT}
float grid(vec2 p, vec2 size, float width) {
  vec2 d = abs(fract(p / size) - 0.5) * size, w = fwidth(p);
  vec2 l = smoothstep(size * 0.5 - width - w, size * 0.5 - width + w, d);
  return max(l.x, l.y) * clamp(1.0 - max(w.x / size.x, w.y / size.y) * 2.0, 0.0, 1.0);
}
void main() {
  vec3 c = color * (0.62 + 0.38 * sun(n));
  if (kind < 0.5) c *= 1.0 + 0.35 * grid(world.xy, vec2(4.0), 0.06);
  else if (kind < 1.5 && abs(n.z) < 0.5) c *= 1.0 - 0.35 * grid(vec2(abs(n.x) > 0.5 ? world.y : world.x, world.z), vec2(4.0), 0.45);
  result = vec4(misty(c, world, eye), 1.0);
}`;
// A rounded cone: two half balls, one at each end. corner.w says which end a corner belongs to.
const PART_VERTEX = `#version 300 es
in vec4 corner; in vec4 a, b, side, color;
uniform mat4 seen;
out vec3 world; out vec3 n; out vec4 tint;
void main() {
  vec3 d = b.xyz - a.xyz;
  vec3 z = dot(d, d) > 1e-12 ? normalize(d) : vec3(0.0, 0.0, 1.0);
  vec3 s = side.xyz - z * dot(side.xyz, z);
  if (dot(s, s) < 1e-4) s = abs(z.x) < 0.8 ? cross(z, vec3(1.0, 0.0, 0.0)) : cross(z, vec3(0.0, 1.0, 0.0));
  vec3 x = normalize(s), y = cross(z, x);
  float wide = abs(side.w), ends = side.w < 0.0 ? 0.08 : 1.0; // below 0: flat ends, a slice of a pipe
  world = mix(a.xyz, b.xyz, corner.w) + (x * corner.x * wide + y * corner.y + z * corner.z * ends) * mix(a.w, b.w, corner.w);
  n = normalize(x * corner.x / wide + y * corner.y + z * corner.z);
  tint = color;
  gl_Position = seen * vec4(world, 1.0);
}`;
const PART_FRAGMENT = `#version 300 es
precision highp float;
in vec3 world; in vec3 n; in vec4 tint;
uniform vec3 eye;
out vec4 result;${LIGHT}
void main() {
  vec3 m = normalize(n), v = normalize(eye - world);
  float shine = pow(max(dot(reflect(-v, m), normalize(vec3(0.4, -0.5, 0.8))), 0.0), 24.0);
  vec3 c = tint.rgb * (0.50 + 0.12 * m.z + 0.48 * sun(m)) + vec3(0.12 * shine + 0.10 * pow(1.0 - max(dot(m, v), 0.0), 3.0));
  result = vec4(misty(mix(c, tint.rgb, tint.a), world, eye), 1.0);
}`;
const SOFT_VERTEX = `#version 300 es
in vec2 corner; in vec3 at; in vec2 look;
uniform mat4 seen; uniform vec3 right, up;
out vec2 p; out float alpha;
void main() {
  p = corner; alpha = look.y;
  gl_Position = seen * vec4(at + (right * corner.x + up * corner.y) * look.x, 1.0);
}`;
const SOFT_FRAGMENT = `#version 300 es
precision highp float;
in vec2 p; in float alpha; uniform vec3 color; out vec4 result;
void main() { result = vec4(color, alpha * smoothstep(1.0, 0.2, length(p))); }`;

function fail(text) {
  message.textContent = text;
  message.hidden = false;
}

function program(gl, vertex, fragment, names) {
  const p = gl.createProgram();
  for (const [type, source] of [[gl.VERTEX_SHADER, vertex], [gl.FRAGMENT_SHADER, fragment]]) {
    const s = gl.createShader(type);
    gl.shaderSource(s, source);
    gl.compileShader(s);
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(s));
    gl.attachShader(p, s);
  }
  gl.linkProgram(p);
  if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p));
  const at = { p };
  for (const name of names) at[name] = gl.getUniformLocation(p, name);
  return at;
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

function capsule(around, rings) { // x, y, z on a ball, and the end it sits at
  const rows = [], out = [];
  for (const end of [0, 1]) {
    for (let i = 0; i <= rings; i++) {
      const a = (end ? i : i - rings) / rings * Math.PI / 2;
      rows.push([Math.cos(a), Math.sin(a), end]);
    }
  }
  const corner = ([r, z, end], k) => [r * Math.cos(k / around * 2 * Math.PI), r * Math.sin(k / around * 2 * Math.PI), z, end];
  for (let i = 0; i + 1 < rows.length; i++) {
    for (let k = 0; k < around; k++) {
      const [a, b, c, d] = [corner(rows[i], k), corner(rows[i], k + 1), corner(rows[i + 1], k + 1), corner(rows[i + 1], k)];
      out.push(...a, ...b, ...c, ...a, ...c, ...d);
    }
  }
  return new Float32Array(out);
}

const mul = (a, k) => [a[0] * k, a[1] * k, a[2] * k];
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const unit = (a) => mul(a, 1 / (Math.hypot(...a) || 1));

function camera(eye, f, r, up, fov, aspect) { // column-major projection * view
  const t = 1 / Math.tan(fov / 2), near = 0.08, far = 1500;
  const a = (far + near) / (near - far), b = 2 * far * near / (near - far), x = -dot(r, eye), y = -dot(up, eye), z = dot(f, eye);
  const sx = t / aspect;
  return new Float32Array([
    sx * r[0], t * up[0], -a * f[0], f[0], sx * r[1], t * up[1], -a * f[1], f[1],
    sx * r[2], t * up[2], -a * f[2], f[2], sx * x, t * y, a * z + b, -z]);
}

// ---- drawing ----
function painter(gl) {
  const box = program(gl, BOX_VERTEX, BOX_FRAGMENT, ['seen', 'low', 'size', 'color', 'eye', 'kind']);
  const part = program(gl, PART_VERTEX, PART_FRAGMENT, ['seen', 'eye']);
  const soft = program(gl, SOFT_VERTEX, SOFT_FRAGMENT, ['seen', 'right', 'up', 'color']);
  const buffer = (data) => {
    const b = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, b);
    if (data) gl.bufferData(gl.ARRAY_BUFFER, data, gl.STATIC_DRAW);
    return b;
  };
  const attribute = (p, name, size, stride, offset, each) => {
    const l = gl.getAttribLocation(p.p, name);
    gl.enableVertexAttribArray(l);
    gl.vertexAttribPointer(l, size, gl.FLOAT, false, stride, offset);
    gl.vertexAttribDivisor(l, each);
  };
  const array = (fill) => { const v = gl.createVertexArray(); gl.bindVertexArray(v); fill(); return v; };

  const boxes = array(() => { buffer(cube()); attribute(box, 'at', 3, 24, 0, 0); attribute(box, 'normal', 3, 24, 12, 0); });
  const partData = buffer(), softData = buffer();
  const rounded = (around, rings) => {
    const mesh = capsule(around, rings);
    const bodyArray = array(() => {
      buffer(mesh);
      attribute(part, 'corner', 4, 16, 0, 0);
      gl.bindBuffer(gl.ARRAY_BUFFER, partData);
      ['a', 'b', 'side', 'color'].forEach((name, i) => attribute(part, name, 4, 64, i * 16, 1));
    });
    return { array: bodyArray, count: mesh.length / 4 };
  };
  const fine = rounded(20, 6), coarse = rounded(6, 1);
  const softs = array(() => {
    buffer(new Float32Array([-1, -1, 1, -1, 1, 1, -1, -1, 1, 1, -1, 1]));
    attribute(soft, 'corner', 2, 8, 0, 0);
    gl.bindBuffer(gl.ARRAY_BUFFER, softData);
    attribute(soft, 'at', 3, 20, 0, 1);
    attribute(soft, 'look', 2, 20, 12, 1);
  });

  return (v, world) => {
    const w = Math.round(canvas.clientWidth * devicePixelRatio), h = Math.round(canvas.clientHeight * devicePixelRatio);
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
    gl.viewport(0, 0, w, h);
    gl.clearColor(0.66, 0.77, 0.88, 1);
    gl.enable(gl.DEPTH_TEST);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    const right = unit(cross(v.fwd, v.up)), up = cross(right, v.fwd);
    const seen = camera(v.eye, v.fwd, right, up, v.fov, w / Math.max(h, 1));

    gl.useProgram(box.p);
    gl.uniformMatrix4fv(box.seen, false, seen);
    gl.uniform3fv(box.eye, v.eye);
    gl.bindVertexArray(boxes);
    const b = world.boxes;
    for (let i = 0; i < b.length; i += 10) {
      gl.uniform3f(box.low, b[i], b[i + 1], b[i + 2]);
      gl.uniform3f(box.size, b[i + 3] - b[i], b[i + 4] - b[i + 1], b[i + 5] - b[i + 2]);
      gl.uniform3f(box.color, b[i + 6], b[i + 7], b[i + 8]);
      gl.uniform1f(box.kind, b[i + 9]);
      gl.drawArrays(gl.TRIANGLES, 0, 36);
    }

    gl.useProgram(part.p);
    gl.uniformMatrix4fv(part.seen, false, seen);
    gl.uniform3fv(part.eye, v.eye);
    const draw = (mesh, from, count) => { // its own upload each: WebGL 2 has no "first instance"
      if (!count) return;
      gl.bindVertexArray(mesh.array);
      gl.bindBuffer(gl.ARRAY_BUFFER, partData);
      gl.bufferData(gl.ARRAY_BUFFER, world.parts.subarray(from * 16, (from + count) * 16), gl.STREAM_DRAW);
      gl.drawArraysInstanced(gl.TRIANGLES, 0, mesh.count, count);
    };
    draw(fine, 0, v.bodyParts);
    draw(coarse, v.bodyParts, v.parts - v.bodyParts - v.marks);

    // see-through things last: the shadow, then the dust
    gl.useProgram(soft.p);
    gl.uniformMatrix4fv(soft.seen, false, seen);
    gl.bindVertexArray(softs);
    gl.bindBuffer(gl.ARRAY_BUFFER, softData);
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
    gl.depthMask(false);
    if (v.shadowSize) {
      gl.uniform3f(soft.right, 1, 0, 0); gl.uniform3f(soft.up, 0, 1, 0); gl.uniform3f(soft.color, 0.05, 0.07, 0.1);
      gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([...v.shadow, v.shadowSize, 0.55 * 0.42 / v.shadowSize]), gl.STREAM_DRAW);
      gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, 1);
    }
    if (v.puffs) {
      gl.uniform3fv(soft.right, right); gl.uniform3fv(soft.up, up); gl.uniform3f(soft.color, 0.86, 0.83, 0.77);
      gl.bufferData(gl.ARRAY_BUFFER, world.puffs, gl.STREAM_DRAW);
      gl.drawArraysInstanced(gl.TRIANGLES, 0, 6, v.puffs);
    }
    gl.depthMask(true);
    gl.disable(gl.BLEND);
    if (v.marks) {
      gl.useProgram(part.p);
      gl.disable(gl.DEPTH_TEST);
      draw(coarse, v.parts - v.marks, v.marks);
    }
  };
}

// ---- controller: pads.js says which one, pad.c does the rest ----
const LABELS = {
  xbox: { shoot: 'RT', l: 'LB', jump: 'A', menu: 'Menu', restart: 'View' },
  sony: { shoot: 'R2', l: 'L1', jump: 'Cross', menu: 'Options', restart: 'Create / Share' },
  nintendo: { shoot: 'ZR', l: 'L', jump: 'A', menu: '+', restart: '\u2212' },
};
const { family } = WebSwingPads;
function layout(pad) {
  if (pad.mapping === 'standard') return 0;
  if (pad.axes.length === 8 && pad.buttons.length === 11) return 1;
  if (family(pad.id) === 'sony' && pad.axes.length >= 6) return 2;
  return 3;
}
// ---- sound ----
function speaker(c) {
  let node = null, context = null, sent = 0, waiting = 0, starting = false;
  return {
    async start() { // browsers want a click or a key first
      if (context) { if (context.state === 'suspended') context.resume().catch(() => {}); return; }
      if (starting || !window.AudioContext || !window.AudioWorkletNode) return;
      starting = true;
      try {
        const own = new AudioContext({ latencyHint: 'interactive' });
        await own.audioWorklet.addModule('audio.js');
        node = new AudioWorkletNode(own, 'web-swing-sound', { numberOfInputs: 0, outputChannelCount: [2] });
        node.port.onmessage = (e) => { waiting = e.data; sent = 0; };
        node.connect(own.destination);
        c.page_sound_rate(own.sampleRate);
        context = own;
      } catch (e) { console.warn('No sound:', e); }
    },
    feed(on) { // about 50 ms ahead
      if (!context || context.state !== 'running' || !on) return;
      const want = Math.min(4096, Math.ceil(context.sampleRate * 0.05) - waiting - sent);
      if (want < 128) return;
      const chunk = new Int16Array(c.memory.buffer, c.page_sound(want), want * 2).slice();
      sent += want;
      let peak = 0;
      for (const s of chunk) peak = Math.max(peak, Math.abs(s));
      this.peak = peak;
      node.port.postMessage(chunk, [chunk.buffer]);
    },
    peak: 0,
    get state() { return context ? context.state : 'none'; },
  };
}

// ---- settings ----
function settingsPanel(c) {
  const rows = $('rows');
  let saved = {};
  try { saved = JSON.parse(localStorage.getItem(STORE)) || {}; } catch (e) { /* no storage: they last as long as the page */ }
  const keep = () => { try { localStorage.setItem(STORE, JSON.stringify(saved)); } catch (e) { /* the same */ } };
  const presets = Object.entries(PRESETS).map(([name, values]) => {
    const b = Object.assign(document.createElement('button'), { type: 'button', textContent: name });
    b.addEventListener('click', () => { all.slice(0, TUNED).forEach((s) => s.set(values[s.name] ?? s.start)); keep(); });
    $('presets').append(b);
    return { b, values };
  });
  function mark() { // which preset the values are
    for (const { b, values } of presets) {
      b.setAttribute('aria-pressed', String(SETTINGS.slice(0, TUNED).every((s) => (saved[s.name] ?? s.number[0]) === (values[s.name] ?? s.number[0]))));
    }
  }
  const all = SETTINGS.map((s, i) => {
    if (s.group) rows.append(Object.assign(document.createElement('h3'), { textContent: s.group }));
    const row = document.createElement('label');
    row.className = 'row';
    row.append(Object.assign(document.createElement('span'), { textContent: s.name }));
    let input, start;
    const text = document.createElement('output');
    if (s.number) {
      const [def, lo, hi, step] = s.number;
      input = Object.assign(document.createElement('input'), { type: 'range', min: lo, max: hi, step });
      start = def;
    } else if (s.choice) {
      input = document.createElement('select');
      s.choice.forEach((name, value) => input.append(Object.assign(document.createElement('option'), { textContent: name, value })));
      start = s.start;
    } else {
      input = Object.assign(document.createElement('input'), { type: 'checkbox' });
      start = s.toggle;
    }
    row.append(input);
    if (s.number) row.append(text);
    rows.append(row);
    const get = () => s.toggle !== undefined ? Number(input.checked) : Number(input.value);
    const apply = () => {
      const v = get();
      if (s.number) text.textContent = s.show ? s.show(v) : v + ' ' + s.number[4];
      c.page_set(i, s.number ? v / s.number[5] : v);
      if (v === start) delete saved[s.name]; else saved[s.name] = v;
      mark();
    };
    const set = (v) => { if (s.toggle !== undefined) input.checked = !!v; else input.value = v; apply(); };
    input.addEventListener('input', () => { apply(); keep(); });
    const old = saved[s.name];
    const fits = s.number ? old >= s.number[1] && old <= s.number[2] : s.choice ? Number.isInteger(old) && !!s.choice[old] : old === 0 || old === 1;
    set(typeof old === 'number' && fits ? old : start);
    return { name: s.name, set, start, input };
  });
  $('defaults').addEventListener('click', () => { all.forEach((s) => s.set(s.start)); keep(); });
  $('wear').addEventListener('click', () => { c.page_wear(); show(false); });
  $('close').addEventListener('click', () => show(false));
  $('open').addEventListener('click', () => show(true));
  panel.addEventListener('submit', (e) => e.preventDefault());

  function show(open) {
    panel.hidden = !open;
    $('tools').hidden = open;
    if (open) { if (document.pointerLockElement) document.exitPointerLock(); presets[0].b.focus(); } else if (document.activeElement) document.activeElement.blur();
  }
  return {
    show,
    get open() { return !panel.hidden; },
    pad(v) { // the controller walks through the panel
      const stops = [...presets.map((p) => p.b), ...all.map((s) => s.input), $('wear'), $('defaults'), $('close')];
      const here = stops.indexOf(document.activeElement);
      const e = stops[here], go = v.padNav & 8 ? 1 : v.padNav & 4 ? -1 : 0;
      if (v.padNav & 3) stops[(here + (v.padNav & 2 ? 1 : stops.length - 1)) % stops.length].focus();
      else if (go && e && e.type === 'range') { e.value = Number(e.value) + go * Number(e.step); e.dispatchEvent(new Event('input')); }
      else if (go && e && e.tagName === 'SELECT') { e.value = Math.min(e.length - 1, Math.max(0, Number(e.value) + go)); e.dispatchEvent(new Event('input')); }
      else if (go && e && e.type === 'button') {
        const [first, count] = here < presets.length ? [0, presets.length] : [stops.length - 3, 3];
        stops[first + (here - first + go + count) % count].focus();
      }
      else if ((v.padConfirm || go) && e && e.type === 'checkbox') { e.checked = !e.checked; e.dispatchEvent(new Event('input')); }
      else if (v.padConfirm && e && e.type === 'button') e.click();
      const now = document.activeElement;
      if (v.padNav && now && now.scrollIntoView) now.scrollIntoView({ block: 'nearest' });
    },
  };
}

let toastTimer = 0;
function say(text) {
  toast.textContent = text;
  toast.hidden = false;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => { toast.hidden = true; }, 3500);
}

function connectButtons() { // one beside "Settings", one in the panel, the same status for both
  const buttons = document.querySelectorAll('.connect'), texts = document.querySelectorAll('.pad-status');
  const update = () => {
    const s = WebSwingPads.status();
    for (const b of buttons) { b.textContent = s.button; b.disabled = s.busy; b.classList.toggle('on', s.connected); }
    for (const t of texts) t.textContent = s.text;
  };
  for (const b of buttons) {
    b.addEventListener('click', () => {
      b.blur(); // Space is for jumping
      if (!WebSwingPads.status().supported) say(WebSwingPads.status().text);
      WebSwingPads.click();
    });
  }
  WebSwingPads.start(update);
}

async function start() {
  connectButtons();
  const gl = canvas.getContext('webgl2', { antialias: true, alpha: false });
  if (!gl) return fail('This page needs WebGL 2, which this browser does not offer.');
  const { instance } = await WebAssembly.instantiate(await (await fetch('web_swing.wasm')).arrayBuffer(), {});
  const c = instance.exports;
  if (c._initialize) c._initialize();
  const paint = painter(gl), settings = settingsPanel(c), sound = speaker(c);
  c.page_reset();

  // ---- keyboard and mouse ----
  let keys = 0, look = [0, 0], reset = false;
  const locked = () => document.pointerLockElement === canvas;
  document.addEventListener('pointerlockchange', () => document.body.classList.toggle('playing', locked()));
  const usePad = (on) => document.body.classList.toggle('pad', on);
  addEventListener('keydown', (e) => {
    sound.start();
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    if (e.code === 'Tab' && !settings.open) { settings.show(true); e.preventDefault(); return; }
    if (settings.open) { if (e.code === 'Escape') { settings.show(false); e.preventDefault(); } return; }
    if (e.target.closest && e.target.closest('a, button')) { if (e.code === 'Space' || e.code === 'Enter') return; }
    usePad(false);
    if (e.code === 'KeyR' && !e.repeat) reset = true;
    if (KEYS[e.code]) { keys |= KEYS[e.code]; e.preventDefault(); }
  });
  addEventListener('keyup', (e) => { keys &= ~(KEYS[e.code] || 0); });
  addEventListener('blur', () => { keys = 0; });
  canvas.addEventListener('mousedown', (e) => {
    sound.start();
    if (settings.open) { settings.show(false); return; }
    if (e.button !== 0) return;
    usePad(false);
    keys |= FIRE;
    if (!locked() && canvas.requestPointerLock) {
      const asked = canvas.requestPointerLock();
      if (asked && asked.catch) asked.catch(() => {}); // refused: looking still works while the button is down
    }
  });
  addEventListener('mouseup', (e) => { if (e.button === 0) keys &= ~FIRE; });
  addEventListener('mousemove', (e) => {
    if (settings.open || !locked() && !(keys & FIRE)) return;
    look[0] += e.movementX; look[1] -= e.movementY;
  });

  // ---- a frame ----
  let padId = '', last = 0, fast = 0;
  const givePad = (dt) => {
    const pad = WebSwingPads.read(dt), at = c.page_pad(), head = new Int32Array(c.memory.buffer, at, 5), numbers = new Float32Array(c.memory.buffer, at + 20, 32);
    head.fill(0);
    if (!pad) return;
    const kind = family(pad.id);
    head.set([1, layout(pad), kind === 'nintendo' ? 1 : 0, Math.min(12, pad.axes.length), Math.min(20, pad.buttons.length)]);
    numbers.fill(0);
    for (let i = 0; i < head[3]; i++) numbers[i] = pad.axes[i];
    for (let i = 0; i < head[4]; i++) numbers[12 + i] = pad.buttons[i].value || (pad.buttons[i].pressed ? 1 : 0);
    if (pad.id !== padId) {
      padId = pad.id;
      for (const e of document.querySelectorAll('[data-pad]')) e.textContent = LABELS[kind][e.dataset.pad];
      say('Controller: ' + pad.id.replace(/\s*\(.*$/, '').slice(0, 48) + (layout(pad) === 3 ? ' (unknown layout, some buttons may be elsewhere)' : ''));
    }
  };
  const frame = (now) => {
    requestAnimationFrame(frame);
    const dt = last ? (now - last) / 1000 : 0;
    last = now;
    if (reset) { c.page_reset(); reset = false; }
    givePad(dt);
    c.page_step(dt, look[0] * 0.0022, look[1] * 0.0022, settings.open ? 0 : keys, settings.open ? 1 : 0);
    look = [0, 0];

    const memory = c.memory.buffer, raw = new Float32Array(memory, c.page_view(), viewSize), v = {};
    for (const name in VIEW) { const [i, n] = VIEW[name]; v[name] = n === 1 ? raw[i] : [...raw.subarray(i, i + n)]; }
    if (v.padUsed) { usePad(true); sound.start(); }
    if (v.padUnplugged) { padId = ''; usePad(false); if (document.hasFocus()) say('Controller gone. Mouse and keyboard still work.'); }
    if (settings.open) {
      if (v.padMenu || v.padCancel) settings.show(false); else settings.pad(v);
    } else if (v.padMenu) settings.show(true);
    sound.feed(!settings.open);

    if (window.webSwingLook) window.webSwingLook(v); // tests look from elsewhere
    paint(v, {
      boxes: new Float32Array(memory, c.page_boxes(), c.page_box_count() * 10),
      parts: new Float32Array(memory, c.page_parts(), v.parts * 16),
      puffs: new Float32Array(memory, c.page_puffs(), v.puffs * 5),
    });
    const text = (at) => { const b = new Uint8Array(memory, at, 16); return String.fromCharCode(...b.subarray(0, b.indexOf(0))); };
    const clip = text(c.page_clip()), move = text(c.page_move());
    fast = v.speed > fast ? v.speed : fast + (v.speed - fast) * 0.004;
    $('speed').firstChild.data = Math.round(v.speed);
    $('best').textContent = ` m/s, lately up to ${Math.round(fast)}`;
    hud.textContent = `${MODES[v.mode]}   ${Math.round(v.height) || 0} m up   swing camera ${v.camOn ? 'on' : 'off'}${move || clip ? '   pose ' + (move || clip) : ''}`;
    window.webSwing = { mode: MODES[v.mode], speed: v.speed, pos: v.pos, web: v.webOn ? v.webTo : null, aim: !!v.aimOk, clip, move, clipTime: v.clipTime,
      events: v.events, parts: v.parts, puffs: v.puffs, pad: !!v.padOn, padId, fwd: v.fwd, sound: sound.state, peak: sound.peak, page: c }; // for looking in from the console
  };
  requestAnimationFrame(frame);
}

start().catch((e) => { fail('The page could not start: ' + e.message); console.error(e); });
