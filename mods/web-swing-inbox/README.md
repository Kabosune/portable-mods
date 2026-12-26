# Web Swing ? GTA script port

The supplied mod grants permission to redistribute, modify and port the script. Its own terms are in [NOTICE.txt](NOTICE.txt). The sandbox uses its existing MIT courier, swing poses and synthesized sounds. No game files, animation packs, audio samples, installers, patchers or VISE installation are required.

## Play

The small dot marks the center of the view. The segmented ring marks the predicted anchor and can move off center when aim assist finds a nearby surface. A dim dot alone means no hit. The sandbox bridge runs the script's normal targeting sweep every aiming frame instead of every third frame, updates the preview after camera motion and hides it immediately on a cast.

- Browser: [Open the test sandbox directly in Web Swing](https://kabosune.github.io/portable-mods/test/?mode=web). Press **Play** or **Tap to Play**.
- Desktop: start the built sandbox with `--mode web`.
- In FPS press **I** or **LB + D-pad Right**, or open **Tab ? Web Swing ? Play Web Swing (I)**. On touch use **Menu ? Play Web Swing**. Look for the third-person courier and WEB SWING heading. **I**, D-pad Up or touch Exit returns to FPS. Rope Swing remains on **O**.
- Aim the white reticle at a building until a segmented circle appears. Hold left mouse, RT or the right **Swing** button. Steer with WASD or the movement stick. Release on the upswing. Tap under 0.3 s for lift. A 1.5 s interval separates shots, with another 0.2 s minimum after detach. A fresh press can be held through cooldown. Keep holding to settle into a hang. Sway sideways, then press forward to circle. Jump during a skid with Space, A or Jump.
- **F8** or **LB + D-pad Right** inside Web Swing stows/equips. **F9**, **V** or **View** toggles the swing camera while retaining third person. **R** or Restart returns to the terrace. For a moving target use **Web Swing ? Start behind the van**, then hold Fire promptly.
- Use the **Web Swing** tab or mobile **Web Swing settings** shortcut. Scroll down in the panel for controls. The 57 numeric settings use separate `web_` keys. Camera, traffic and alternate skid selection also persist. **Reset to source defaults** resets tuning and presentation, not current flight. Use Save Settings to keep edits. The old approximation's unused break-angle slider is gone because the supplied script does not release at that angle.

## Provenance

- The corrected `WebShooters-GTA6.zip` is 60,016,646 bytes, SHA-256 `fbcf102db082c3ede94c99a2fd8afcb5963d5a7f8effee693581b88722953ed3`. Its root README explicitly permits redistribution, modification and ports. The supplied script has no release number. The ZIP timestamps it 2026-12-18 20:01:32 and the README 2026-12-25 18:41:08. VISE 0.5.2 in the README identifies a loader version, not a mod version.
- `WebShooters-GTA6/Webs/web_swing.luau` is 79,633 bytes, SHA-256 `e1da4b6234c9fc1b4db8b537df8921f721ba0d39555bd2575b1d39d89d51698b`. It has its own terms, separate from the repository's MIT license. No proprietary GTA or Fortnite assets are distributed. The mod's README identifies third-party sounds and animations, with no separate rights evidence for those assets. OpenRage, VISE and their dependencies are omitted. Luau 0.680 is MIT. Its notices and the script permission are available from **Web Swing ? Web Swing credits and licenses** in the application.
- A separate Switch binary package describes its own C rewrite and credits dreddsy. Its license is not used for this port. No legacy GPL code is linked into this mode.

## What runs

CMake embeds the compatibility prelude, **verbatim corrected script** and native bindings from `source/`. The pinned Luau compiler compiles the embedded bytes once on first entry. Each restart uses a fresh VM and runs the supplied tick and HUD callbacks. The compatibility layer replaces engine services. Gameplay functions are never rewritten or re-ordered.

| Script lines | Local behavior |
|---|---|
| 1?130 | The original F, TUNE, CURVE, clip durations, vector functions and camera basis run. Ray queries use Jolt world geometry plus an analytically intersected moving vehicle. Unedited settings retain the script's double literals. |
| 131?206 | The source selects sound variants, gains, pitch-independent loop levels and clip timing. Eight filtered-noise layers and six synthesized transient families replace WAV files. Variation is in timing and level, with no sampled source sounds. |
| 207?397 | The hidden carrier and streamed prop pool become an immediately available position controller and beam renderer. The controller writes the swept script position to Jolt. Dynamic particles stand in for native packs. The host uses normal sandbox walking and jumping outside script control. |
| 398?538 | Direct ray, two eight-ray rings, height scaling, near/normal tests, eight edge probes, alternating hands, launch, virtual pivot, vehicle offset, edge launch, centimeter release math and six nonrepeating trick decks execute in the script. |
| 539?747 | Piecewise reel curve, five-probe slide sweeps and four clearance probes, input dead zone, circling, tow friction, catch-up, variable horizontal caps, calm, slack, impacts, clearance, landing, skid jumps and orientation run in source order. |
| 748?854 | The source picks the animation ID, phase and transition, then computes camera smoothing, zoom boost curve, collision and vertical field of view. The sandbox supplies a 4.55 m shoulder camera and 50? base vertical FOV. |
| 855?978 | Fire, jump and equip are mapped onto sandbox input. The MIT swing-poses skeleton and courier substitute animated performances for game clips, with timed crossfades, scarf and bag physics, ground limits and one/two-hand IK. Current-frame palms replace delayed native bone prediction. Beams replace segmented props. The source controls extension, impact, three lingering fans, loose strand and skid dust. |
| 979?1131 | The real update handles aim cadence, gates, cooldown, moving anchors, release, handoff, camera, effects and sound. The HUD callback supplies projected aim marks and peripheral speed lines. The sandbox adds speed and cooldown text. |

Time is simulation seconds with menu pauses. The first source tick uses 1/30 s, then clamps elapsed time to 1/240?0.1 s and evaluates ceil(dt ? 60) equal substeps. Absolute script timers advance once per rendered frame. Positions are Z-up metres with the script origin one metre above feet. The source performs its own centimetre conversions for release. Gravity is applied once during script control.

### Limits

The avenue has one constant-speed orange vehicle with a moving box collider, no traffic AI or driveable interiors. It wraps after 790 m, exercising the script's lost-target rule. The city has no GTA water, ladder, death, parachute, vehicle occupancy, ped swapping, animation streaming, damage, ragdoll or mission systems. Their original checks remain in the script, with neutral values or fixture flags where appropriate. The source's native loading waits and retry paths, fallback HUD line for missing props and emergency carrier fallback are bypassed by locally available geometry. The script's actual trick IDs select equivalent original performances. Some phase variants share clips. No visual or audio identity with GTA or exact engine parity is claimed.

## Rebuild and checks

Use the [sandbox build instructions](../../sandbox/README.md). CMake downloads the [Luau 0.680 source](https://github.com/luau-lang/luau/tree/e190754565fd9aae95d81007902fe184193b0689) at a pinned SHA-256. For offline builds set `FETCHCONTENT_SOURCE_DIR_LUAU` to an existing checkout at that revision. No original ZIP, host-side script compiler or generated bytecode file is needed. Build the native `web_swing_test` and `web_mode_test` targets and run `ctest -R "^web_(mode|swing)_test$" --output-on-failure` from the build directory.

The focused trace test runs fresh VMs with the original settings tables and with the sandbox bindings, comparing position, velocity, radius, attachment and camera FOV each frame for tap, steering/release, vehicle tow and long hold at 60 or 30 Hz. Both use the same local world and script. It also checks real palm anchors, animation activity, camera response, vehicle loss, ladder gating, tuning, reset and serialization. The application test covers Jolt and mode isolation. There is no capture from a running GTA installation.
