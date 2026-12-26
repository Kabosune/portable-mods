# Web Swing

Start the sandbox with `--mode web`, open a web build with `?mode=web`, or choose **Web Swing → Play Web Swing** in the menu. On phones, Play Web Swing is near the top of the menu. From FPS, press **I** or hold **LB** and press **D-pad Right**. Repeat to leave. D-pad Up or touch Exit also leaves.

Aim high at a building across the avenue. A green dot means you can cast. Press and hold **left mouse**, **RT**, or touch **Swing**. Steer with WASD or the movement stick. Forward pumps, back brakes and reverses, and sideways bends the arc. Release on the upswing. Tap for less than 0.30 s for lift. Wait 1.50 s between casts and press again. Keep holding without steering to settle into a hang, then sway sideways and press forward to circle. Jump on foot or during a skid. Use **V** or touch **View** for a simple chase view. **R** or Restart returns to the terrace.

The Web Swing tab exposes 34 controls in six groups. **Reset to source defaults** restores the modeled values. Use **Save Settings** to persist edits or a reset in the sandbox INI. The independent `web_` keys do not select or edit a Rope Swing preset. Both modes use the existing district and swing touch layout.

## Evidence and scope

Read-only inspection of the two supplied archives in the local agent inbox. SHA-256 values identify the exact packages.

- `WebShooters-GTA6.zip` — `8E604DE608547AE2226229DD6F2F5145E2D89F4AE68284E2FB9BFB3B3F0810FD`. The root README describes gameplay. The unversioned generated `Webs/web_swing.luau` header refers to a template and game data. Its settings describe metres already converted from centimetres, including estimated tuning. No SPDX, copyright or license statement found in that file. License files are scoped to Patcher, VISE and Luau. The script uses VISE and game natives. Its commit and redistribution rights are unverified.
- `Web_Shooters.7z` — `3E3763DF9648D97AF96FEA85FA0AAA9CFA356490290A76C2F5E3E1E196574AEC`. Switch package `kabosune.web-shooters` version `0.1.2-alltest1`. LICENSE says MIT, Copyright (c) 2026 KaboWabo/Kabosune. The manifest credits KaboWabo/Kabosune and dreddsy, requires KaeGae Core >=0.9 and lists subsdk3. SOURCE.txt describes a C rewrite in Kabosune/oot-remake-modding, mods/web-shooters, citing dreddsy/GTA-6-Webshooters commit `59bf974eae3ba79d773db172b80ae48ead9f6e52`. The archive contains a binary and no C source. README lists subsdk2 and a 35,823-byte license inconsistent with the actual files. The stated MIT terms cannot establish licensing for the separate Luau file or game assets.

This is an independent implementation using gameplay descriptions and numerical settings only. No archive code, binary, animation, audio, loader, patcher or other assets are included. No upstream notices apply to copied code because none was copied. The old GPL implementation was excluded. The new core uses C++17 standard headers and host vector operations. The sandbox supplies collision, input and rendering through its existing dependencies.

## Model and limitations

The only source preset here is the generated GTA ZIP script's combined `F` and `TUNE` tables. The test locks all 34 exposed defaults to those numeric values. The Switch archive provides no verifiable preset. The model uses 24.5 m/s as its correction cap and 14 m as the lateral limit. Unmodeled settings include the length-dependent reel curve, extra descent and input factors, slow detection, repeat timing beyond shot cooldown, vehicle and pose parameters. Reset restores all exposed settings. It does not restart the current flight.

The sandbox uses Z-up metres, seconds, m/s and m/s². No second division by 100 is needed. For example 48 m reach, 21 m/s cruise and 18 m/s² gravity correspond to 4800 cm, 2100 cm/s and 1800 cm/s². At 120 Hz the tap threshold is 36 steps and cooldown is 180. Integration subdivides frames to at most 1/120 s, uses exponential drag per second and converts angle settings to radians.

The model approximates targeting with a direct ray and two rings of assisted rays to elevated walls or ceilings. A separate virtual pivot reduces lateral pull. A bounded radial correction takes up slack, then climbs toward a 5 m minimum. Clearance uses the district street elevation. The first arc, drag onset, release carry, orbit steering and ground transitions are approximations. There is no claim of frame parity, native reel curve replication or Switch binary equivalence. The sandbox has static anchors, no vehicle towing, game-specific traversal states, stunt clips, source camera effects or sound pack. The FPS camera and simple chase figure are local visuals. F8 is already used in the sandbox.

Build the sandbox CMake target `web_swing_test` with testing enabled and run `ctest -R "^web_swing_test$" --output-on-failure` in the build directory. It exercises the core, a synthetic wall host and the real settings serializer without starting a game.
