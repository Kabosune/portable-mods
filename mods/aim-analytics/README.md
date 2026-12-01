# aim-analytics

Engine-agnostic pure-C11 FPS aim and duel analytics core. Any game, aim trainer, or sandbox can feed per-frame aim samples, target events, and shot/duel events, and read structured metrics, coaching recommendations, auto-routines, A/B settings comparisons, and JSON/CSV exports.

## Metrics Covered

- **Flicks & Clicking:** reaction time (spawn → first movement toward target), acquisition time (→ crosshair on target), TTK, Fitts' Law Index of Difficulty ($\log_2(D/W + 1)$) & throughput (bits/s), overshoot & undershoot split across **8 direction octants**, corrective submovement count, angular error at shot, first-shot hit %, head/upper/limb split, and **worst-engagement path replay**.
- **Tracking:** time-on-target %, RMS angular error, signed lead/lag along target velocity, direction-reversal reaction latency, smoothness score (jerk + speed variance), and downsampled tracking error timeline.
- **Stability:** jitter RMS (deg) and drift (deg/s) while holding on a still target.
- **Dynamic Clicking Timing:** shots fired early vs. late relative to a moving target crossing the crosshair.
- **Movement Aiming:** moving vs. standing accuracy split and mean player speed at shot (counter-strafe discipline).
- **1v1 Duel:** round win rate, damage dealt/taken, TTK, time to first damage, and crosshair placement error to enemy head on first line-of-sight.
- **Session & Coaching:** 6-axis skill profile radar, consistency score, within-session fatigue slope, per-device breakdown, plain-language coaching tips, auto-routine builder, settings A/B compare, adaptive difficulty (~75% target success), and zero-dependency JSON/CSV export + JSON session import.

See [PORTING.md](PORTING.md) for integration instructions.
