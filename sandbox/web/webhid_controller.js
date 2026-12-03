// Optional WebHID bridge for Sony DualSense / DualSense Edge / DualShock 4 IMU gyro + touchpad.
// Isolated from the standard Web Gamepad API so browsers without navigator.hid work normally.
(function (global) {
  'use strict';

  const SONY_VID = 0x054c;
  const DUALSENSE_PIDS = new Set([0x0ce6, 0x0df2]);
  const DUALSHOCK4_PIDS = new Set([0x05c4, 0x09cc]);

  const GYRO_TO_RAD_S = (1.0 / 16.0) * (Math.PI / 180.0); // matches SDL3 uncalibrated PS4/PS5 scale
  const ACCEL_TO_MS2 = 9.80665 / 8192.0;

  let activeDevice = null;
  let statusCallback = null;
  const fingerActive = [false, false];

  function notifyStatus(connected, label) {
    if (typeof statusCallback === 'function') {
      statusCallback(connected, label);
    }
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

  function onInputReport(event) {
    const data = event.data;
    const reportId = event.reportId;
    const pid = event.device.productId;
    const isDualSense = DUALSENSE_PIDS.has(pid);

    let gyroOff = -1;
    let accelOff = -1;
    let tp0Off = -1;
    let tp1Off = -1;
    let tpMaxX = 1919.0;
    let tpMaxY = isDualSense ? 1079.0 : 941.0;

    if (isDualSense) {
      if (reportId === 0x01 && data.byteLength >= 40) {
        // USB DualSense full report (payload starts after reportId byte)
        gyroOff = 15;
        accelOff = 21;
        tp0Off = 32;
        tp1Off = 36;
      } else if (reportId === 0x31 && data.byteLength >= 41) {
        // Bluetooth DualSense full report (1-byte BT header at offset 0)
        gyroOff = 16;
        accelOff = 22;
        tp0Off = 33;
        tp1Off = 37;
      }
    } else if (DUALSHOCK4_PIDS.has(pid)) {
      if (reportId === 0x01 && data.byteLength >= 42) {
        // USB DualShock 4 full report
        gyroOff = 12;
        accelOff = 18;
        tp0Off = 34;
        tp1Off = 38;
      } else if (reportId === 0x11 && data.byteLength >= 44) {
        // Bluetooth DualShock 4 full report (2-byte BT header)
        gyroOff = 14;
        accelOff = 20;
        tp0Off = 36;
        tp1Off = 40;
      }
    }

    if (gyroOff < 0 || accelOff + 6 > data.byteLength) return;

    const gx = data.getInt16(gyroOff, true) * GYRO_TO_RAD_S;
    const gy = data.getInt16(gyroOff + 2, true) * GYRO_TO_RAD_S;
    const gz = data.getInt16(gyroOff + 4, true) * GYRO_TO_RAD_S;
    const ax = data.getInt16(accelOff, true) * ACCEL_TO_MS2;
    const ay = data.getInt16(accelOff + 2, true) * ACCEL_TO_MS2;
    const az = data.getInt16(accelOff + 4, true) * ACCEL_TO_MS2;

    if (global.Module && global.Module._sb_web_push_webhid_imu) {
      global.Module._sb_web_push_webhid_imu(gx, gy, gz, ax, ay, az);
    }
    if (tp0Off >= 0) {
      parseTouchpadFinger(data, tp0Off, 0, tpMaxX, tpMaxY);
      parseTouchpadFinger(data, tp1Off, 1, tpMaxX, tpMaxY);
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
        await device.receiveFeatureReport(0x02);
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
  };
})(window);
