# Porting Guide: `aim-analytics`

Compile [`core/aim_analytics.c`](core/aim_analytics.c) alongside [`core/aim_analytics.h`](core/aim_analytics.h) as C11 (zero external dependencies beyond the C standard library and `-lm`).

## Integration Flow

1. **Start a run:**
   ```c
   aa_run_t run;
   aa_settings_snapshot_t snap = {0};
   /* populate snap.tag, snap.weapon, snap.sens_cm_per_360, snap.fov_deg, ... */
   aa_run_begin(&run, AA_SKILL_STATIC_CLICKING, &snap, now_sec, 30.0f);
   ```
2. **Feed target & frame events each sim tick:**
   - Call `aa_on_target_spawn` / `aa_on_target_update` / `aa_on_target_despawn` with target angular position/velocity/size relative to the shooter's eye (`+yaw` right, `+pitch` up, degrees).
   - Call `aa_on_frame` with effective aim angles (`camera + reticle` when using `mods/free-aim`), reticle offset, FOV, active input device, raw input delta magnitudes, and player horizontal speed (m/s).
   - Call `aa_on_shot` whenever a shot fires (passing pellet counts for shotguns, hit/kill flags, hitbox zone, damage, and player speed).
   - For 1v1 duels, also call `aa_on_duel_round_begin`, `aa_on_player_damaged`, and `aa_on_duel_round_end`.
3. **Finish & persist:**
   - Call `aa_run_finish(&run, now_sec, score, diff_level, iso_timestamp, &summary)`.
   - Add to an `aa_session_t` with `aa_session_add_run(&session, &summary)`.
   - Generate coaching tips (`aa_generate_recommendations`), auto-routines (`aa_build_auto_routine`), 6-axis radar (`aa_session_summarize`), or A/B comparisons (`aa_compare_snapshots`).
   - Save/load session history via `aa_export_session_json` / `aa_import_session_json` and append rows via `aa_export_csv_header` / `aa_export_run_csv_row`.

## Verification

Run `scripts/run-tests.ps1` (builds `core/test_aim_analytics.c` with `-std=c11 -O2 -Wall -Wextra -Werror`).
