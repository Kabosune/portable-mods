# zoom-sens

Portable, header-only pure-C11 helper for **true optical magnification** and **natural zoom sensitivity** (0% monitor-distance / focal-length matching).

## Why

- **True magnification:** Dividing FOV linearly (`fov / M`) over-magnifies wide FOVs (at 75° vertical FOV, `75 / 2 = 37.5°` is actually ~2.25× optical magnification, not 2×). True `M×` magnification scales the projected half-plane:
  $$\tan(\text{fov}_{\text{zoomed}}/2) = \frac{\tan(\text{fov}_{\text{hip}}/2)}{M}$$
  Blending ADS in tangent space keeps both the apparent zoom speed and the sensitivity transition smooth.
- **Zero-slider natural zoom sensitivity:** Scaling look deltas every frame by
  $$k = \frac{\tan(\text{fov}_{\text{current}}/2)}{\tan(\text{fov}_{\text{hip}}/2)}$$
  matches screen-space reticle motion near the crosshair at every zoom level — including mid-transition — with nothing for the player to tune. Because aspect ratio cancels out of the tangent ratio, `k` is identical for vertical and horizontal FOV.

## API (`core/zoom_sens.h`)

- `float zs_magnified_fov(float hip_fov_deg, float magnification, float ads_blend);`
- `float zs_effective_magnification(float current_fov_deg, float hip_fov_deg);`
- `float zs_sens_scale(float current_fov_deg, float hip_fov_deg, float md_coeff);` (`md_coeff = 0.0f` for focal-length / 0% MD)
- `float zs_focal_scale(float current_fov_deg, float hip_fov_deg);`

See [PORTING.md](PORTING.md) for integration notes (including Flick Stick and `free-aim` rules).
