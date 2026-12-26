# Rules for agents in this repo

## The owner is using this PC while you test

Test runs never capture or confine the real mouse, and never pop up or focus a window.

- **Use the free-mouse switch.** The game then acts as if the mouse were captured, and takes look, clicks and keys from events sent to its page or window.
  - Web: open the page with `?free-mouse`. It is on by itself in headless and automated browsers (`navigator.webdriver`), but add it anyway.
  - Desktop: `--free-mouse`, or set `SANDBOX_FREE_MOUSE=1` once for your script. The window stays hidden. `--smoke-frames` runs always have it.
- Run browsers headless, with their own temporary profile. Send input to the page or window; never move the real cursor or use system-wide input.
- A build from before the switch existed (older branches, older downloads) ignores it. Merge `main` first, or replace `requestPointerLock` before the page loads.
- If a check really needs the real capture, keep it to a second or two and release the cursor even when the check fails.
- Afterwards close every browser, game and server you started. A hidden game keeps running until you stop it.

Details: [sandbox/README.md](sandbox/README.md#testing-without-taking-the-mouse).
