// SPDX-License-Identifier: GPL-3.0-only
// Which controller the page listens to: a DualSense or DualShock 4 straight through WebHID, or any pad of the Gamepad API.
// Never both at once. mit/webhid_controller.js opens the pad and reads its reports; it hands them to window.Module.
'use strict';

(function (global) {
  const SONY = 0x054c;
  const NAMES = { 0x0ce6: 'DualSense', 0x0df2: 'DualSense Edge', 0x05c4: 'DualShock 4', 0x09cc: 'DualShock 4' };
  // bits of webhid_controller.js for buttons 0 to 16 of the standard mapping; 6 and 7 are the triggers
  const BITS = [0, 1, 2, 3, 9, 10, -1, -1, 4, 6, 7, 8, 11, 12, 13, 14, 5];
  const DIRECT = -2; // the "index" of the WebHID pad
  const bridge = global.SandboxWebHID, hid = navigator.hid;
  const supported = !!(bridge && bridge.isSupported() && hid);

  let device = null, report = null; // the open pad and its newest report
  let streams = false, quiet = 0;   // it sends all the time; seconds of play since the last report
  let busy = false, wanted = true;  // wanted: false after "Disconnect", until the next click
  let current = -1, others = 0, letGo = false, note = '', changed = () => {};
  const frozen = new Map();         // Gamepad API pads that may still show what was held when WebHID took over

  function family(id) {
    if (/057e|nintendo|switch pro|pro controller|joy-?con/i.test(id)) return 'nintendo';
    if (/054c|sony|playstation|dualsense|dualshock|^wireless controller/i.test(id)) return 'sony';
    return 'xbox';
  }
  const hex = (n) => n.toString(16).padStart(4, '0');
  const gamepads = () => (navigator.getGamepads ? [...navigator.getGamepads()].filter((p) => p && p.connected) : []);
  // Some browsers leave the numbers out of the name. A PlayStation pad without them counts as the same one.
  const same = (p) => !!device && family(p.id) === 'sony' && (!/054c/i.test(p.id) || p.id.toLowerCase().includes(hex(device.productId)));
  const pressed = (p) => p.buttons.some((b) => b.pressed);
  const moving = (p) => pressed(p) || p.axes.some((a) => Math.abs(a) > 0.3);

  global.Module = Object.assign(global.Module || {}, {
    _sb_web_push_webhid_gamepad(lx, ly, rx, ry, lt, rt, mask) {
      const buttons = BITS.map((bit, i) => {
        const value = i === 6 ? lt : i === 7 ? rt : mask >>> bit & 1;
        return { value, pressed: value > 0.1 };
      });
      report = { axes: [lx, -ly, rx, -ry], buttons };
      quiet = 0;
    },
    _sb_web_push_webhid_imu() { streams = true; }, // only full reports carry it, and those never pause
    _sb_web_set_webhid_connected(on) { if (!on && !bridge.isConnected()) lost(); },
  });

  let settled = 0; // no reconnecting before this time

  function lost() { // for one frame nothing is connected, so the web lets go
    if (!device) return;
    for (const p of gamepads()) if (same(p)) frozen.set(p.index, p.timestamp);
    device = report = null;
    letGo = true;
    current = -1;
    changed();
  }

  // connect() in webhid_controller.js always asks for a pad with the browser's list. This answers for the list when the pad is
  // already allowed, and remembers which one it was.
  async function open(known) {
    let chosen = null, gone = false;
    const ask = hid.requestDevice;
    const left = (e) => { gone = gone || e.device === chosen; };
    busy = true;
    note = known ? 'Connecting…' : 'Choose the controller in the browser\'s list.';
    changed();
    const slow = known && setTimeout(() => { note = 'The controller does not answer. Unplug it, or turn it off and on again.'; changed(); }, 4000);
    hid.addEventListener('disconnect', left);
    Object.defineProperty(hid, 'requestDevice', { configurable: true, value: async (filters) => {
      const list = known ? [known] : await ask.call(hid, filters);
      chosen = list[0] || null;
      return list;
    } });
    report = null;
    streams = false;
    quiet = 0;
    try {
      const ok = await bridge.connect();
      if (ok && gone) { await bridge.disconnect(); note = 'The controller was unplugged.'; return false; }
      if (!ok) { note = 'No controller was chosen, or the browser refused access. Click to try again.'; return false; }
      device = chosen;
      current = DIRECT;
      note = '';
      return true;
    } catch (e) {
      note = !chosen ? 'The browser refused access to controllers. Allow HID devices for this page in its site settings, then try again.'
        : 'The controller could not be opened. Close other programs that use it, then try again.';
      if (!known) console.info('Controller:', e.message);
      return false;
    } finally {
      delete hid.requestDevice;
      hid.removeEventListener('disconnect', left);
      clearTimeout(slow);
      busy = false;
      changed();
    }
  }

  async function allowed() { // pads this page was given before and that are here now
    try { return (await hid.getDevices()).filter((d) => d.vendorId === SONY && NAMES[d.productId]); } catch (e) { return []; }
  }
  async function again(tries) { // without a click: at the start, and when an allowed pad is plugged in or comes back
    if (!wanted || busy || device) return;
    const early = settled - performance.now();
    if (early > 0) { setTimeout(() => again(tries), early + 1); return; }
    const [pad] = await allowed();
    if (!pad || !wanted || busy || device) return;
    if (!await open(pad) && tries > 1) setTimeout(() => again(tries - 1), 600); // the system may still be getting it ready
  }

  async function click() {
    if (busy) return;
    if (!supported) { note = ''; changed(); return; }
    if (device) {
      wanted = false;
      await bridge.disconnect();
      lost();
      note = 'Disconnected. Click to connect a controller.';
      changed();
      return;
    }
    const skipList = wanted;
    wanted = true;
    const [pad] = skipList ? await allowed() : [];
    if (busy || device) return;
    if (!(pad && await open(pad))) await open(null);
  }

  // The pad to use for this frame, in the shape of a Gamepad, or null.
  function read(dt) {
    if (!document.hasFocus()) return null;
    if (letGo) { letGo = false; return null; }
    const step = Math.min(Math.max(dt, 0) || 0, 0.1);
    const list = gamepads().filter((p) => {
      if (same(p)) return !report && !streams; // until its first report, WebHID has nothing better
      if (frozen.has(p.index) && frozen.get(p.index) === p.timestamp) return false;
      frozen.delete(p.index);
      return true;
    });
    let direct = null;
    if (device && report) {
      quiet += step;
      if (!streams || quiet < 0.75) direct = Object.assign({ id: `${NAMES[device.productId]} (WebHID Vendor: 054c Product: ${hex(device.productId)})`, index: DIRECT, mapping: 'standard' }, report);
    }
    const old = current === DIRECT ? direct : list.find((p) => p.index === current);
    let pad = old || direct || list[0] || null;
    const touched = list.find((p) => p !== pad && pressed(p));
    if (pad && pad === direct) {
      // Another pad takes over only while this one lies still: tools like Steam show the same pad a second time, as an Xbox one.
      others = touched && !moving(direct) ? others + step : 0;
      if (others > 0.25) pad = touched;
    } else if (pad) {
      others = 0;
      if (!pressed(pad)) pad = direct && moving(direct) ? direct : touched || pad;
    }
    current = pad ? pad.index : device ? DIRECT : -1;
    return pad;
  }

  function status() {
    const name = device ? NAMES[device.productId] : '';
    const pad = gamepads()[0];
    let text = note;
    if (!text && device) text = `${name} connected.`;
    if (!text && pad) text = `${pad.id.replace(/\s*\(.*$/, '').slice(0, 40)} connected.`;
    if (!text) text = supported ? 'DualSense or DualShock 4: click Connect controller. Any other: plug it in or pair it, then press a button on it.'
      : 'This browser cannot connect a controller from the page. Plug it in or pair it by Bluetooth, then press any button on it.';
    return { text, button: device ? 'Disconnect controller' : 'Connect controller', connected: !!device, busy, supported };
  }

  function start(onChange) {
    changed = onChange;
    addEventListener('gamepadconnected', () => { if (!busy) note = ''; changed(); });
    addEventListener('gamepaddisconnected', () => changed());
    if (supported) {
      hid.addEventListener('disconnect', (e) => {
        if (e.device !== device) return;
        settled = performance.now() + 300; // webhid_controller.js is still closing it, and would close it again once it is back
        lost();
        note = 'Controller disconnected. It connects by itself when it is back.';
        changed();
        setTimeout(() => again(3), 600); // from Bluetooth to the cable, it is another device
      });
      hid.addEventListener('connect', () => again(3));
      again(3);
    }
    changed();
  }

  global.WebSwingPads = { start, click, read, status, family };
})(window);
