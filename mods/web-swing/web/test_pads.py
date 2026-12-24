# SPDX-License-Identifier: GPL-3.0-only
"""Simulated controllers on the built test page: WebHID reports, Gamepad API pads, both at once, refusals, cables pulled out.

    python web/test_pads.py <folder made by build.sh, or the page's address> [chromium | firefox] [part]

Parts, to run side by side: none, 0ce6, 0df2, 05c4, 09cc, both, refused. Without one, all of them. Needs Playwright for Python and Microsoft Edge (or Playwright's Firefox). No real controller is involved."""
import functools
import http.server
import socketserver
import sys
import threading

from playwright.sync_api import sync_playwright

HARNESS = r"""
(() => {
  for (const name of ['drawArrays', 'drawArraysInstanced']) WebGL2RenderingContext.prototype[name] = () => {}; // thousands of frames: nothing to see
  let next = null; // frames run when the test says so
  window.requestAnimationFrame = (f) => { next = f; return 1; };
  let now = 1000;
  window.go = (n, fps = 60) => { for (let i = 0; i < n; i++) { now += 1000 / fps; const f = next; next = null; if (f) f(now); } };
  window.pads = [null, null, null, null];
  Object.defineProperty(navigator, 'getGamepads', { configurable: true, value: () => window.pads });
  window.pad = (index, id, mapping = 'standard') => { pads[index] = { id, index, mapping, connected: true, timestamp: 1, axes: [0, 0, 0, 0],
    buttons: [...Array(17)].map(() => ({ value: 0, pressed: false })) }; };
  window.press = (index, b, v) => { pads[index].buttons[b] = { value: v, pressed: v > 0.1 }; pads[index].timestamp++; };
  if (window.NO_HID) { delete Navigator.prototype.hid; return; }

  const hid = new EventTarget();
  hid.asked = 0; hid.list = []; hid.mine = []; hid.answer = 'first';
  hid.getDevices = async () => hid.mine.filter((d) => d.here);
  Object.setPrototypeOf(hid, { __proto__: EventTarget.prototype, requestDevice: async ({ filters }) => {
    hid.asked++;
    if (hid.answer === 'throw') throw new DOMException('Access denied by policy.', 'SecurityError');
    if (hid.answer === 'none') return [];
    const d = hid.list.find((x) => x.here && filters.some((f) => f.vendorId === x.vendorId && f.productId === x.productId));
    if (!d) return [];
    if (!hid.mine.includes(d)) hid.mine.push(d);
    return [d];
  } });
  Object.defineProperty(navigator, 'hid', { configurable: true, value: hid });
  window.sony = (productId, bluetooth, productName = 'Wireless Controller') => {
    const d = Object.assign(new EventTarget(), { vendorId: 0x054c, productId, productName, opened: false, here: true, full: !bluetooth, broken: false, opens: 0, features: [] });
    d.open = async () => { d.opens++; if (d.broken) throw new DOMException('Failed to open the device.', 'NotAllowedError'); d.opened = true; };
    d.close = async () => { await new Promise((r) => setTimeout(r, 50)); d.opened = false; };
    d.receiveFeatureReport = async (id) => { d.features.push(id); if (!d.here) throw new DOMException('gone', 'NetworkError'); d.full = true; return new DataView(new ArrayBuffer(41)); };
    // s: lx ly rx ry 0..255, l2 r2 0..255, hat 0..8, b0 (square 16, cross 32, circle 64, triangle 128), b1 (L1 1, R1 2, create 16, options 32), b2
    d.send = (s = {}) => {
      if (!d.opened || !d.here) return;
      const v = { lx: 128, ly: 128, rx: 128, ry: 128, l2: 0, r2: 0, hat: 8, b0: 0, b1: 0, b2: 0, ...s };
      const five = productId === 0x0ce6 || productId === 0x0df2, sticks = [v.lx, v.ly, v.rx, v.ry], b = [v.hat | v.b0, v.b1 | (v.l2 ? 4 : 0) | (v.r2 ? 8 : 0), v.b2];
      let id, bytes;
      if (!d.full) { id = 1; bytes = [...sticks, ...b, v.l2, v.r2]; }
      else if (five) { id = bluetooth ? 0x31 : 1; bytes = Array(bluetooth ? 77 : 63).fill(0); const at = bluetooth ? 1 : 0;
        [...sticks, v.l2, v.r2, 7, ...b].forEach((x, i) => { bytes[at + i] = x; }); [32, 36].forEach((i) => { bytes[at + i] = 0x80; }); }
      else { id = bluetooth ? 0x11 : 1; bytes = Array(bluetooth ? 77 : 63).fill(0); const at = bluetooth ? 2 : 0; if (bluetooth) bytes[0] = 0xc0;
        [...sticks, ...b, v.l2, v.r2].forEach((x, i) => { bytes[at + i] = x; }); [34, 38].forEach((i) => { bytes[at + i] = 0x80; }); }
      d.dispatchEvent(Object.assign(new Event('inputreport'), { device: d, reportId: id, data: new DataView(new Uint8Array(bytes).buffer) }));
    };
    d.play = (n, s) => { for (let i = 0; i < n; i++) { d.send(s); go(1); } };
    d.unplug = () => { d.here = false; hid.dispatchEvent(Object.assign(new Event('disconnect'), { device: d })); };
    d.plug = () => { d.here = true; d.opened = false; d.full = !bluetooth; hid.dispatchEvent(Object.assign(new Event('connect'), { device: d })); };
    hid.list.push(d);
    return d;
  };
})();"""

good = True


def check(name, ok, extra=""):
    global good
    good &= bool(ok)
    print("PASS" if ok else "FAIL", name, extra, flush=True)


def wait(p, what):  # not the default way, which waits for animation frames
    p.wait_for_function(what, polling=30, timeout=8000)


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a):
        pass


def main():
    target, engine = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "chromium"
    part = sys.argv[3] if len(sys.argv) > 3 else ""
    wants = lambda name: engine != "firefox" and part in ("", name)
    if not target.startswith("http"):
        socketserver.BaseServer.handle_error = lambda *a: None  # a closed page may still be loading something
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=target))
        threading.Thread(target=server.serve_forever, daemon=True).start()
        target = f"http://127.0.0.1:{server.server_port}/index.html"
    with sync_playwright() as pw:
        browser = pw.firefox.launch() if engine == "firefox" else pw.chromium.launch(channel="msedge")
        errors = []

        def page(before=""):
            context = browser.new_context(viewport={"width": 1100, "height": 720})
            p = context.new_page()
            p.on("console", lambda m: errors.append(m.text) if m.type in ("error", "warning") else None)
            p.on("pageerror", lambda e: errors.append(str(e)))
            p.add_init_script(before + HARNESS)
            p.goto(target)
            for _ in range(200):
                if p.evaluate("go(1), !!window.webSwing"):
                    break
                p.wait_for_timeout(25)
            return p, p.evaluate

        def state(p):
            return p.evaluate("({ ...webSwing, page: 0, label: document.querySelector('[data-pad=shoot]').textContent, prompts: document.body.classList.contains('pad'),"
                              " text: document.querySelector('.pad-status').textContent, button: document.querySelector('.connect').textContent })")

        # ---- without WebHID ----
        if engine == "firefox" or part in ("", "none"):
            p, js = page("window.NO_HID = true;")
            s = state(p)
            check("no WebHID: the button is there and the way round is explained", p.locator("#tools .connect").is_visible() and "Plug it in or pair it" in s["text"])
            p.click("#tools .connect")
            check("no WebHID: a click says so too", "Plug it in" in js("document.getElementById('toast').textContent"))
            firefox_id = "054c-0ce6-DualSense Wireless Controller"
            js(f"pad(0, '{firefox_id}', ''); pads[0].axes = [0, 0, 0, -1, -1, 0, 0, 0, 0, 1.28571]; go(3); press(0, 7, 1); go(40)")
            s = state(p)
            check("no WebHID: Firefox' own layout swings with PlayStation prompts", s["mode"] == "on a web" and s["label"] == "R2", s["mode"])
            js("pads[0] = null; go(5)")
            check("no WebHID: unplugged, the web lets go", state(p)["web"] is None)
            p.click("#open")
            for preset, top in (("Blazing", 300), ("Fast", 170), ("Classic", None)):
                p.click(f'#presets button:text-is("{preset}")')
                check(f"settings: {preset} sets the sliders", js("JSON.parse(localStorage.getItem('web-swing-settings'))['Top speed'] ?? null") == top
                      and js("document.querySelector('#presets [aria-pressed=true]').textContent") == preset)
            p.context.close()

        for product, name in ((0x0CE6, "DualSense"), (0x0DF2, "DualSense Edge"), (0x05C4, "DualShock 4"), (0x09CC, "DualShock 4")):
            if not wants(f"{product:04x}"):
                continue
            for bluetooth in (0, 1):
                way = f"{name} {product:04x} {'Bluetooth' if bluetooth else 'USB'}:"
                p, js = page()
                js(f"window.d = sony({product}, {bluetooth}); go(5)")
                p.click("#tools .connect")
                wait(p, "webSwing && document.querySelector('.connect').textContent.startsWith('Disconnect')")
                s = state(p)
                check(way, s["text"] == f"{name} connected.", s["text"])
                js("d.play(5)")
                s = state(p)
                check(way + " at rest nothing moves", s["pad"] and s["speed"] < 0.01 and not s["prompts"], s["speed"])
                js("d.play(40, { ly: 0 })")
                check(way + " full stick runs, PlayStation prompts", state(p)["speed"] > 6.8 and state(p)["label"] == "R2", state(p)["speed"])
                a = js("webSwing.fwd")
                js("d.play(20, { rx: 255, ry: 60 })")
                b = js("webSwing.fwd")
                check(way + " right stick looks right and up", a[0] * b[1] - a[1] * b[0] < -0.1 and b[2] > a[2])
                js("d.play(5, { r2: 80 })")
                check(way + " R2 at 31 % is not a shot", state(p)["web"] is None)
                js("d.play(40, { r2: 100 })")
                check(way + " R2 at 39 % swings", state(p)["mode"] == "on a web")
                js("d.play(5, { r2: 55 })")
                check(way + " and holds down to 20 %", state(p)["web"])
                js("d.play(3); d.play(300); d.play(5, { b1: 1 }); d.play(2, { b1: 1, hat: 2 }); d.play(9)")
                check(way + " L1 + right takes them off", state(p)["mode"] == "off", state(p)["mode"])
                js("d.play(2, { b0: 32 }); d.play(6)")
                check(way + " Cross jumps", state(p)["pos"][2] > 0.3)
                js("d.play(80); d.play(2, { b1: 32 }); d.play(2)")
                check(way + " Options opens the settings", p.locator("#settings").is_visible())
                p.context.close()

        if wants("both"):
            # ---- Bluetooth that stays with its short reports ----
            p, js = page()
            js("window.d = sony(0x0ce6, 1); d.receiveFeatureReport = async () => { throw new DOMException('no', 'NetworkError'); }; go(3)")
            p.click("#tools .connect")
            wait(p, "document.querySelector('.connect').textContent.startsWith('Disconnect')")
            js("d.play(3); d.play(30, { r2: 255 }); go(120)")
            check("short Bluetooth reports: they swing, and a pause between them means nothing changed", state(p)["web"])
            p.context.close()

            # ---- the same pad twice ----
            p, js = page()
            same = "DualSense Wireless Controller (STANDARD GAMEPAD Vendor: 054c Product: 0ce6)"
            js(f"pad(0, '{same}'); window.d = sony(0x0ce6, 0); go(3); press(0, 0, 1); go(1); press(0, 0, 0); go(30)")
            check("Gamepad API alone: works before the click", state(p)["pad"] and "054c" in state(p)["padId"])
            p.click("#tools .connect")
            wait(p, "document.querySelector('.connect').textContent.startsWith('Disconnect')")
            js("d.play(60)")
            js("press(0, 7, 1); d.play(20)")
            check("both: the Gamepad API's copy is not listened to", state(p)["web"] is None and "WebHID" in state(p)["padId"], state(p)["padId"])
            js("press(0, 7, 0); go(2); window.jumps = 0; for (let i = 0; i < 40; i++) { if (i === 3) press(0, 0, 1); if (i === 9) press(0, 0, 0); d.send(i > 4 && i < 9 ? { b0: 32 } : {}); const z = webSwing.pos[2]; go(1); if (webSwing.pos[2] > 0.01 && z <= 0.01) jumps++; }")
            check("both: one press is one jump", js("jumps") == 1, js("jumps"))
            js("d.play(60); pad(1, 'Xbox 360 Controller (XInput STANDARD GAMEPAD)'); for (let i = 0; i < 40; i++) { press(1, 7, 1); d.send(i > 3 ? { r2: 255 } : {}); go(1); }")
            check("a tool's Xbox copy of it: still one pad, one web", "WebHID" in state(p)["padId"] and state(p)["web"], state(p)["padId"])
            js("press(1, 7, 0); d.play(5); d.play(200)")
            js("for (let i = 0; i < 20; i++) { press(1, 0, 1); d.play(1); } press(1, 0, 0); d.play(3)")
            check("another pad takes over while this one lies still", "Xbox" in state(p)["padId"] and state(p)["label"] == "RT", state(p)["padId"])
            js("d.play(10, { ly: 0 })")
            check("and back", "WebHID" in state(p)["padId"] and state(p)["label"] == "R2")
            js("pads[1] = null; d.play(120)")

            # ---- unplugged on a web, and back ----
            js("d.play(2, { b1: 16 }); d.play(60); d.play(40, { r2: 255 })")
            check("on a web", state(p)["mode"] == "on a web")
            js("press(0, 7, 1); d.unplug(); go(1)")
            s = state(p)
            check("unplugged: the web lets go on the next frame", s["web"] is None and s["mode"] == "flying" and s["button"] == "Connect controller", s["mode"])
            js("go(30)")
            check("what the Gamepad API still shows as held does nothing", state(p)["web"] is None and not state(p)["pad"])
            asked = js("navigator.hid.asked")
            js("press(0, 7, 0); d.plug()")
            wait(p, "document.querySelector('.connect').textContent.startsWith('Disconnect')")
            js("d.play(3); d.play(2, { b1: 16 }); d.play(60); d.play(40, { r2: 255 })")
            check("plugged in again: back without a click", state(p)["web"] and js("navigator.hid.asked") == asked and "connected" in state(p)["text"])
            for _ in range(8):  # a loose cable: gone and back at once
                js("d.unplug(); go(1); d.plug()")
                wait(p, "document.querySelector('.connect').textContent.startsWith('Disconnect')")
                p.wait_for_timeout(80)
                js("d.play(3)")
                if not state(p)["pad"]:
                    break
            check("gone and back at once: still heard", state(p)["pad"])
            js("d.play(5, { r2: 255 }); go(60)")
            check("a pad that falls silent lets go too", state(p)["web"] is None)
            js("d.play(5)")
            check("and is heard again", state(p)["pad"])
            js("window.bt = sony(0x0ce6, 1); navigator.hid.mine.push(bt); d.unplug(); go(2)")
            wait(p, "bt.opened && document.querySelector('.connect').textContent.startsWith('Disconnect')")
            js("bt.play(5); bt.play(5, { ly: 0 })")
            check("from the cable to Bluetooth by itself", state(p)["pad"] and state(p)["speed"] > 1 and js("bt.features.length") == 1)
            p.click("#tools .connect")
            wait(p, "document.querySelector('.connect').textContent.startsWith('Connect')")
            p.wait_for_timeout(1500)
            check("Disconnect stays disconnected", js("!bt.opened && !d.opened") and "Disconnected" in state(p)["text"])
            js("press(0, 0, 1); go(2); press(0, 0, 0); go(2)")
            check("then the Gamepad API is used again", state(p)["pad"] and "WebHID" not in state(p)["padId"], state(p)["padId"])
            p.click("#tools .connect")
            wait(p, "document.querySelector('.connect').textContent.startsWith('Disconnect')")
            check("the next click shows the browser's list", js("navigator.hid.asked") == asked + 1)
            p.context.close()

        if wants("refused"):
            # ---- allowed before ----
            p, js = page()
            js("window.d = sony(0x0ce6, 0); navigator.hid.mine.push(d); d.plug()")
            wait(p, "document.querySelector('.connect').textContent.startsWith('Disconnect')")
            check("allowed earlier: connects without a click", js("navigator.hid.asked") == 0)
            p.context.close()

            # ---- refusals ----
            p, js = page()
            js("window.d = sony(0x0ce6, 0); navigator.hid.answer = 'none'")
            for answer, words in (("none", "No controller was chosen"), ("throw", "refused access")):
                js(f"navigator.hid.answer = '{answer}'")
                p.click("#tools .connect")
                wait(p, "!document.querySelector('.connect').disabled")
                check(f"refused ({answer})", words in state(p)["text"] and not js("d.opened"), state(p)["text"])
            js("navigator.hid.answer = 'first'; d.broken = true")
            p.click("#tools .connect")
            wait(p, "!document.querySelector('.connect').disabled")
            check("in use by another program", "could not be opened" in state(p)["text"])
            js("d.broken = false; go(2)")
            p.click("#open")
            p.click("#settings .connect")
            wait(p, "document.querySelector('.connect').textContent.startsWith('Disconnect')")
            check("then it works, from the settings", "DualSense connected." == p.locator("#settings .pad-status").inner_text())
            js("d.receiveFeatureReport = () => new Promise((_, no) => { window.fail = no; }); 0")
            p.click("#settings .connect")
            wait(p, "document.querySelector('.connect').textContent.startsWith('Connect')")
            wait(p, "!d.opened")
            js("document.querySelector('#settings .connect').click()")
            wait(p, "!!window.fail")
            js("d.unplug(); fail(new DOMException('gone', 'NetworkError'))")
            wait(p, "!document.querySelector('.connect').disabled")
            check("unplugged while connecting", state(p)["button"] == "Connect controller" and "unplugged" in state(p)["text"], state(p)["text"])
            js("go(5)")
            p.context.close()
        print("console:", errors)
        browser.close()
    print("ALL PASSED" if good and not errors else "FAILED")
    return 0 if good and not errors else 1


if __name__ == "__main__":
    sys.exit(main())
