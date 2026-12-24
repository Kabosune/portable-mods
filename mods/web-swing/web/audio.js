// SPDX-License-Identifier: GPL-3.0-only
// Plays what ../fx/web_swing_sound.c worked out: main.js posts interleaved stereo chunks a little ahead of time.
'use strict';

class WebSwingSound extends AudioWorkletProcessor {
  constructor() {
    super();
    this.chunks = [];
    this.at = 0;
    this.left = [0, 0]; // the last sample, faded out when nothing comes: no click
    this.port.onmessage = (e) => { if (e.data) this.chunks.push(e.data); else { this.chunks = []; this.at = 0; } };
  }
  process(_, outputs) {
    const l = outputs[0][0], r = outputs[0][1] || l;
    let waiting = -this.at / 2;
    for (const c of this.chunks) waiting += c.length / 2;
    for (let i = 0; i < l.length; i++) {
      if (this.chunks.length) {
        const c = this.chunks[0];
        this.left[0] = c[this.at++] / 32768;
        this.left[1] = c[this.at++] / 32768;
        if (this.at >= c.length) { this.chunks.shift(); this.at = 0; }
      } else {
        this.left[0] *= 0.97;
        this.left[1] *= 0.97;
      }
      l[i] = this.left[0];
      r[i] = this.left[1];
    }
    this.port.postMessage(Math.max(0, waiting - l.length)); // frames still here
    return true;
  }
}
registerProcessor('web-swing-sound', WebSwingSound);
