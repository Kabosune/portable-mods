# Porting Guide: `zoom-sens`

Drop [`core/zoom_sens.h`](core/zoom_sens.h) into any C11/C++ project (header-only, `<math.h>` only).

## Integration Checklist

1. **Compute zoomed FOV in tangent space:**
   ```c
   float current_fov = zs_magnified_fov(hip_fov_deg, weapon_magnification, ads_amount);
   ```
   Pass `ads_amount` after your smoothstep/easing curve (0 = hip, 1 = full ADS).

2. **Compute live zoom sensitivity scale every frame:**
   ```c
   float k = zs_focal_scale(current_fov, hip_fov_deg);
   /* or zs_sens_scale(current_fov, hip_fov_deg, md_coeff) if exposing monitor-distance coeff */
   ```
   Using `current_fov` (not target FOV) ensures sensitivity glides smoothly throughout the ADS animation instead of snapping.

3. **Which inputs to scale (and which NOT to scale):**
   - **Scale by `k`:** Mouse look deltas, right-stick look rate (`weighty-aim` output), gyro look deltas, and touch drag look deltas.
   - **Do NOT scale by `k`:** Absolute-angle turns such as **Flick Stick** (`wa_process_flick`), quick-turn 180° bindings, or scripted camera animations — those represent physical world angles and must stay 1:1.

4. **Interaction with `mods/free-aim`:**
   - Pass `in.fov_scale = zs_focal_scale(current_fov, hip_fov_deg)` (identical to `fa_fov_scale`).
   - `free-aim` scales its elliptical deadzone `(zone_x, zone_y)` by `fov_scale`, keeping the ellipse the same screen fraction at every zoom.
   - Scaling look deltas by `k` before `fa_step()` moves the unlocked reticle the same number of screen pixels per unit of hand movement, matching the zoomed camera turn rate seamlessly when hitting the zone edge.
   - Divide out `free-aim`'s internal `ads_sens` factor (or set `cfg.ads_sens = 1.0f`) so `k` and `fa_cfg.ads_sens` never double-scale.

## Verification

Run `scripts/run-tests.ps1` (compiles `core/test_zoom_sens.c` with `-std=c11 -Wall -Wextra -Werror`).
