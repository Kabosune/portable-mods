// Optional WebHID bridge for Sony DualSense / DualSense Edge / DualShock 4 full input + IMU gyro + touchpad.
// Parses sticks, triggers, D-pad, and buttons directly from HID reports (USB 0x01, BT 0x31/0x11, BT simple 0x01)
// so controllers keep full gameplay input even when Chromium's Web Gamepad API stops updating after BT full-report mode.
(function (global) {
  'use strict';

  const SONY_VID = 0x054c;
  const DUALSENSE_PIDS = new Set([0x0ce6, 0x0df2]);
  const DUALSHOCK4_PIDS = new Set([0x05c4, 0x09cc]);

  const GYRO_TO_RAD_S = (1.0 / 16.0) * (Math.PI / 180.0); // matches SDL3 uncalibrated PS4/PS5 scale
  const ACCEL_TO_MS2 = 9.80665 / 8192.0;

  // Must match kWebHidBtn* constants in sandbox/src/control_helpers.h
  const BTN_SOUTH          = 1 << 0;  // Cross
  const BTN_EAST           = 1 << 1;  // Circle
  const BTN_WEST           = 1 << 2;  // Square
  const BTN_NORTH          = 1 << 3;  // Triangle
  const BTN_BACK           = 1 << 4;  // Create / Share
  const BTN_GUIDE          = 1 << 5;  // PS
  const BTN_START          = 1 << 6;  // Options
  const BTN_LEFT_STICK     = 1 << 7;  // L3
  const BTN_RIGHT_STICK    = 1 << 8;  // R3
  const BTN_LEFT_SHOULDER  = 1 << 9;  // L1
  const BTN_RIGHT_SHOULDER = 1 << 10; // R1
  const BTN_DPAD_UP        = 1 << 11;
  const BTN_DPAD_DOWN      = 1 << 12;
  const BTN_DPAD_LEFT      = 1 << 13;
  const BTN_DPAD_RIGHT     = 1 << 14;
  const BTN_TOUCHPAD       = 1 << 15; // Touchpad click

  let activeDevice = null;
  let statusCallback = null;
  const fingerActive = [false, false];

  function notifyStatus(connected, label) {
    if (typeof statusCallback === 'function') {
      statusCallback(connected, label);
    }
  }

  function normalizeStickU8(raw) {
    const s16 = raw * 257 - 32768;
    return s16 < 0 ? (s16 / 32768.0) : (s16 / 32767.0);
  }

  function dpadHatToMask(hat) {
    switch (hat & 0x0f) {
      case 0: return BTN_DPAD_UP;
      case 1: return BTN_DPAD_UP | BTN_DPAD_RIGHT;
      case 2: return BTN_DPAD_RIGHT;
      case 3: return BTN_DPAD_DOWN | BTN_DPAD_RIGHT;
      case 4: return BTN_DPAD_DOWN;
      case 5: return BTN_DPAD_DOWN | BTN_DPAD_LEFT;
      case 6: return BTN_DPAD_LEFT;
      case 7: return BTN_DPAD_UP | BTN_DPAD_LEFT;
      default: return 0;
    }
  }

  function decodeButtonsMask(btn0, btn1, btn2) {
    let mask = dpadHatToMask(btn0 & 0x0f);
    if (btn0 & 0x10) mask |= BTN_WEST;
    if (btn0 & 0x20) mask |= BTN_SOUTH;
    if (btn0 & 0x40) mask |= BTN_EAST;
    if (btn0 & 0x80) mask |= BTN_NORTH;

    if (btn1 & 0x01) mask |= BTN_LEFT_SHOULDER;
    if (btn1 & 0x02) mask |= BTN_RIGHT_SHOULDER;
    if (btn1 & 0x10) mask |= BTN_BACK;
    if (btn1 & 0x20) mask |= BTN_START;
    if (btn1 & 0x40) mask |= BTN_LEFT_STICK;
    if (btn1 & 0x80) mask |= BTN_RIGHT_STICK;

    if (btn2 & 0x01) mask |= BTN_GUIDE;
    if (btn2 & 0x02) mask |= BTN_TOUCHPAD;
    return mask >>> 0;
  }

  function releaseTouchpadFingers() {
    for (let f = 0; f < 2; ++f) {
      if (fingerActive[f]) {
        fingerActive[f] = false;
        if (global.Module && global.Module._sb_web_push_webhid_touchpad) {
          global.Module._sb_web_push_webhid_touchpad(0, f, 2, 0.0, 0.0); // TPA_UP = 2
        }
      }
    }
  }

  function parseTouchpadFinger(data, offset, fingerIndex, maxX, maxY) {
    if (offset + 3 >= data.byteLength) return;
    const counter = data.getUint8(offset);
    const active = (counter & 0x80) === 0;
    const b1 = data.getUint8(offset + 1);
    const b2 = data.getUint8(offset + 2);
    const b3 = data.getUint8(offset + 3);
    const rawX = b1 | ((b2 & 0x0f) << 8);
    const rawY = (b2 >> 4) | (b3 << 4);
    const nx = Math.min(1.0, Math.max(0.0, rawX / maxX));
    const ny = Math.min(1.0, Math.max(0.0, rawY / maxY));

    const wasActive = fingerActive[fingerIndex];
    const push = global.Module && global.Module._sb_web_push_webhid_touchpad;
    if (active && !wasActive) {
      fingerActive[fingerIndex] = true;
      if (push) push(0, fingerIndex, 0, nx, ny); // TPA_DOWN = 0
    } else if (active && wasActive) {
      if (push) push(0, fingerIndex, 1, nx, ny); // TPA_MOVE = 1
    } else if (!active && wasActive) {
      fingerActive[fingerIndex] = false;
      if (push) push(0, fingerIndex, 2, nx, ny); // TPA_UP = 2
    }
  }

  // Pure parser used by onInputReport and exposed for automated tests.
  function parseReport(pid, reportId, data) {
    if (!data || typeof data.byteLength !== 'number') return null;
    const isDualSense = DUALSENSE_PIDS.has(pid);
    const isDualShock4 = DUALSHOCK4_PIDS.has(pid);
    if (!isDualSense && !isDualShock4) return null;

    let base = -1;
    let ps5FullLayout = false;
    let gyroOff = -1;
    let accelOff = -1;
    let tp0Off = -1;
    let tp1Off = -1;
    const tpMaxX = 1919.0;
    const tpMaxY = isDualSense ? 1079.0 : 941.0;

    if (isDualSense) {
      if (reportId === 0x31 && data.byteLength >= 41) {
        // Bluetooth DualSense full report (1-byte BT header at offset 0)
        base = 1;
        ps5FullLayout = true;
        gyroOff = 16;
        accelOff = 22;
        tp0Off = 33;
        tp1Off = 37;
      } else if (reportId === 0x01 && data.byteLength >= 40 && data.byteLength !== 77) {
        // USB DualSense full report (63 bytes after reportId)
        base = 0;
        ps5FullLayout = true;
        gyroOff = 15;
        accelOff = 21;
        tp0Off = 32;
        tp1Off = 36;
      } else if (reportId === 0x01 && data.byteLength >= 9) {
        // Bluetooth DualSense simple report (9 or 77 bytes): PS5SimpleStatePacket_t (sticks/buttons/triggers only)
        base = 0;
        ps5FullLayout = false;
      }
    } else if (isDualShock4) {
      if (reportId >= 0x11 && reportId <= 0x19 && data.byteLength >= 44 && (data.getUint8(0) & 0x80) !== 0) {
        // Bluetooth DualShock 4 full report (2-byte BT header)
        base = 2;
        ps5FullLayout = false;
        gyroOff = 14;
        accelOff = 20;
        tp0Off = 36;
        tp1Off = 40;
      } else if (reportId === 0x01 && data.byteLength >= 42) {
        // USB DualShock 4 full report
        base = 0;
        ps5FullLayout = false;
        gyroOff = 12;
        accelOff = 18;
        tp0Off = 34;
        tp1Off = 38;
      } else if (reportId === 0x01 && data.byteLength >= 9) {
        // Bluetooth DualShock 4 simple report
        base = 0;
        ps5FullLayout = false;
      }
    }

    if (base < 0 || base + 9 > data.byteLength) return null;
    if (ps5FullLayout && base + 10 > data.byteLength) return null;

    const rawLx = data.getUint8(base + 0);
    const rawLy = data.getUint8(base + 1);
    const rawRx = data.getUint8(base + 2);
    const rawRy = data.getUint8(base + 3);

    let rawLt, rawRt, btn0, btn1, btn2;
    if (ps5FullLayout) {
      rawLt = data.getUint8(base + 4);
      rawRt = data.getUint8(base + 5);
      btn0  = data.getUint8(base + 7);
      btn1  = data.getUint8(base + 8);
      btn2  = data.getUint8(base + 9);
    } else {
      btn0  = data.getUint8(base + 4);
      btn1  = data.getUint8(base + 5);
      btn2  = data.getUint8(base + 6);
      rawLt = data.getUint8(base + 7);
      rawRt = data.getUint8(base + 8);
    }

    // Digital trigger fallback (mirrors SDL3 PS4/PS5 drivers)
    if (rawLt === 0 && (btn1 & 0x04)) rawLt = 255;
    if (rawRt === 0 && (btn1 & 0x08)) rawRt = 255;

    const out = {
      gamepad: {
        lx: normalizeStickU8(rawLx),
        ly: -normalizeStickU8(rawLy), // +Y up
        rx: normalizeStickU8(rawRx),
        ry: -normalizeStickU8(rawRy), // +Y up
        lt: rawLt / 255.0,
        rt: rawRt / 255.0,
        buttons: decodeButtonsMask(btn0, btn1, btn2),
      },
      imu: null,
      tp0Off: tp0Off,
      tp1Off: tp1Off,
      tpMaxX: tpMaxX,
      tpMaxY: tpMaxY,
    };

    if (gyroOff >= 0 && accelOff + 6 <= data.byteLength) {
      out.imu = {
        gx: data.getInt16(gyroOff, true) * GYRO_TO_RAD_S,
        gy: data.getInt16(gyroOff + 2, true) * GYRO_TO_RAD_S,
        gz: data.getInt16(gyroOff + 4, true) * GYRO_TO_RAD_S,
        ax: data.getInt16(accelOff, true) * ACCEL_TO_MS2,
        ay: data.getInt16(accelOff + 2, true) * ACCEL_TO_MS2,
        az: data.getInt16(accelOff + 4, true) * ACCEL_TO_MS2,
      };
    }

    return out;
  }

  function onInputReport(event) {
    const parsed = parseReport(event.device.productId, event.reportId, event.data);
    if (!parsed) return;

    const gp = parsed.gamepad;
    if (global.Module && global.Module._sb_web_push_webhid_gamepad) {
      global.Module._sb_web_push_webhid_gamepad(gp.lx, gp.ly, gp.rx, gp.ry, gp.lt, gp.rt, gp.buttons);
    }

    if (parsed.imu && global.Module && global.Module._sb_web_push_webhid_imu) {
      const m = parsed.imu;
      global.Module._sb_web_push_webhid_imu(m.gx, m.gy, m.gz, m.ax, m.ay, m.az);
    }

    if (parsed.tp0Off >= 0) {
      parseTouchpadFinger(event.data, parsed.tp0Off, 0, parsed.tpMaxX, parsed.tpMaxY);
      parseTouchpadFinger(event.data, parsed.tp1Off, 1, parsed.tpMaxX, parsed.tpMaxY);
    }
  }

  async function disconnect() {
    if (!activeDevice) return;
    const dev = activeDevice;
    activeDevice = null;
    try {
      dev.removeEventListener('inputreport', onInputReport);
      if (dev.opened) await dev.close();
    } catch (_) {}
    releaseTouchpadFingers();
    if (global.Module && global.Module._sb_web_set_webhid_connected) {
      global.Module._sb_web_set_webhid_connected(0, 0);
    }
    notifyStatus(false, '');
  }

  async function connect() {
    if (!('hid' in navigator)) {
      throw new Error('WebHID is not supported in this browser.');
    }

    const devices = await navigator.hid.requestDevice({
      filters: [
        { vendorId: SONY_VID, productId: 0x0ce6 }, // DualSense
        { vendorId: SONY_VID, productId: 0x0df2 }, // DualSense Edge
        { vendorId: SONY_VID, productId: 0x09cc }, // DualShock 4 v2
        { vendorId: SONY_VID, productId: 0x05c4 }, // DualShock 4 v1
      ],
    });
    if (!devices || devices.length === 0) return false;

    await disconnect();
    const device = devices[0];
    if (!device.opened) {
      await device.open();
    }

    // Request calibration/feature report to switch Bluetooth PS5/PS4 pads into full IMU report mode.
    try {
      if (DUALSENSE_PIDS.has(device.productId)) {
        await device.receiveFeatureReport(0x05);
      } else if (DUALSHOCK4_PIDS.has(device.productId)) {
        try {
          await device.receiveFeatureReport(0x02);
        } catch (_) {
          await device.receiveFeatureReport(0x05);
        }
      }
    } catch (_) {
      // USB devices already stream full reports without needing the BT feature report.
    }

    activeDevice = device;
    device.addEventListener('inputreport', onInputReport);

    if (global.Module && global.Module._sb_web_set_webhid_connected) {
      global.Module._sb_web_set_webhid_connected(1, 1);
    }
    notifyStatus(true, device.productName || 'PlayStation Controller');
    return true;
  }

  if ('hid' in navigator && navigator.hid && typeof navigator.hid.addEventListener === 'function') {
    navigator.hid.addEventListener('disconnect', function (ev) {
      if (activeDevice && ev.device === activeDevice) {
        disconnect();
      }
    });
  }

  global.SandboxWebHID = {
    isSupported: function () { return typeof navigator !== 'undefined' && 'hid' in navigator; },
    isConnected: function () { return activeDevice !== null; },
    connect: connect,
    disconnect: disconnect,
    onStatusChange: function (cb) { statusCallback = cb; },
    _parseReport: parseReport,
    _onInputReport: onInputReport,
  };
})(window);
