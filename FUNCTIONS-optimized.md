# HL2VRU Function Reference (optimized build)

Base: `b82e8b7` + Part 2 patches 2.1–2.6 (commit `a562d1d`, branch `optimized-part2-b82e8b7`).
This document describes the OPTIMIZED build after the patches. No function exists only in the baseline.
Entries marked `[2.x]` note behavior preservation after the corresponding patch.

All strings and console identifiers are in English. Defaults below are the shipped
`files/cfg/hl2vru_settings.cfg` values. ConVars (`hl2vru_*`) are archived by the engine;
the in-game menu (console: `hl2vru_menu`) writes `hl2vru_settings.cfg` on Apply only.
`hl2vru_wofs.cfg` (exec'd by the add-on) chains `exec hl2vru_settings.cfg`.

## 1. Weapon Weight Simulation

| Item | Description |
|---|---|
| `hlvr_weight_enabled` | Master switch for weight. Default `1`. `0` = no weight. |
| `hlvr_weight_mult` | Overall strength. Default `5.175`. Lower = lighter, higher = heavier. |
| `hlvr_weight_blend_pos` | Positional lag. Default `0.16`. `0` = no positional lag. |
| `hlvr_weight_blend_ang` | Turning lag. Default `0.09`. `0` = no turning lag. |
| `hlvr_weight_accmult` / `hlvr_weight_maxacc` / `hlvr_weight_maxvel` / `hlvr_weight_minvel` / `hlvr_weight_turn_speed` / `hlvr_weight_veldampen` / `hlvr_weight_boundaryradius` | Advanced caps and damping, tunable in the menu. |
| `hl2vru_weight_realtime_dt` | `1` (default) uses real frame time for the weight spring. |
| Per-weapon mass | `hl2vru_wofs.cfg` + menu per-weapon entries. Pistol/revolver near default, SMG heavier, long guns/launchers heaviest. |

Behavior: steady, direction-independent inertia. Pose/weight integration stays unchanged after
patches; pose frame timestamp and shoulder caches are internal only `[2.1]`.

## 2. Virtual Stock (shoulder-assisted two-handed aiming)

| Item | Description |
|---|---|
| `hlvr_virtualstock_strength` | Default `0.85`. `0` = off. `1` = strongest. |
| `hlvr_virtualstock_offset_fwd` / `hlvr_virtualstock_offset_right` / `hlvr_virtualstock_offset_up` | Shoulder offset in game units (default `-5` / `2` / `-6`). |
| `hlvr_virtualstock_max_shoulder_dist` | Default `16`. Beyond this distance the stock stops helping. |
| `hlvr_virtualstock_lock_roll` | `1` (default) = two-handed weapons ignore wrist roll. |
| `hl2vru_weapon_offsets` | `1` (default) = Unleashed per-weapon hand positions. |

`hl2vru_pose_enable` (default `1`) is the master switch for pose/weight/stock/offsets together.
`0` restores normal HL2VR behavior.

## 3. Grip-Holster & pickups

| Item | Description |
|---|---|
| `hlvr_control_grip_holster_mode` | `1` = release grip to holster, press grip to re-equip. Interactions have priority over holster retrieval; a holstered weapon takes priority over loose pickups. |
| `hlvr_toggle_grab` | Normal HL2VR option: `1` = one grip press instead of holding. |

Hands select loose weapons via the engine Use lookup; only in-hand weapons use localized
helpers. Foregrip lookup is cached per `SvFeat_Reset()` (RPG two-hand scans cached indices,
including a lazy refresh when no foregrip exists yet) `[2.2]`.

## 4. Universal Melee

| Item | Description |
|---|---|
| `hlvr_allow_generic_melee` | `1` (default) = swing any weapon or empty hands to hit. |
| `sk_plr_dmg_melee_generic` | Default `7.5`. |
| `hl2vru_melee_speed_hand` / `hl2vru_melee_speed_weapon` / `hl2vru_melee_speed_controller` | Swing-speed thresholds (defaults `110` / `170` / `100`). |

Damage logic, hit detection, and the `test_melee` command are unchanged by the patches.
Only the speed-gate fetch is hoisted: `handVel` is read solely when the speed exceeds the
threshold, so slow ticks keep the same no-hit result `[2.2]`.

## 5. Revolver fixes (.357)

| Item | Description |
|---|---|
| `hl2vru_recoil_restore` | `1` (default) = restores the stronger Unleashed .357 recoil. |
| `hl2vru_recoil_357_vmin` / `hl2vru_recoil_357_vmax` / `hl2vru_recoil_357_pitch` / `hl2vru_recoil_357_yaw` | Restored recoil scaling and kick angles. |
| `hl2vru_tracer_fix` | `1` (default) = align the bullet line to the visible muzzle instead of the barrel-offset origin. |
| `hl2vru_recoil_kick` / `hl2vru_recoil_kick_pitch` / `hl2vru_recoil_kick_yaw` / `hl2vru_recoil_kick_ms` | Physical recoil kick (defaults `1` / `4.5` / `1.2` / `260`). |

Recoil math is untouched. The single-thread comment above the `s_active` state is documentation
only `[2.6]`.

## 6. Physical sight / laser alignment

Per weapon `id` 0–29 (357 = `1`):

| Item | Description |
|---|---|
| `hl2vru_sight_enable_<id>` | `0` = barrel-aligned (default). Non-zero enables laser offset correction. |
| `hl2vru_sight_right_<id>` / `hl2vru_sight_left_<id>` / `hl2vru_sight_up_<id>` / `hl2vru_sight_higher_<id>` | Offsets in degrees; right/left are horizontal, up/higher vertical. |

Behavior: the laser beam no longer follows the barrel; the console warns once per weapon
(`sight: weapon id=N has a deliberate laser offset ...`, re-armed on `Sight_Reset`). Endpoint and
beam paths share one correction helper `[2.3]`; only log wording paths changed slightly
(the beam now shares the once-per-weapon warning). `hl2vru_sight_values 1` prints all 30
weapons' values for diagnostics (DIAG builds).

## 7. In-game menu

Open: console command `hl2vru_menu`. Pages: Main, Posture, Laser, Weapon, Weight, Rest,
Diagnostics (names per `BuildPages`). Footer: Apply (writes `hl2vru_settings.cfg` and closes),
Cancel (discards). `hl2vru_menu_close` (DIAG) closes without applying.

After patch `[2.4]` the menu builds identically; internally rows carry a `RowKind`
(Label/Bool/Slider) instead of repeated `dynamic_cast`, and the Diagnostics command palette uses
a cached `s_cachedOptions` list. No page, label, range, or default changed.

## 8. Diagnostics (DIAG builds only, `HL2VRU_DIAG=1`)

- `hl2vru_debug 1` — verbose `[HL2VRU] server/client pose:` lines (dt, lag, mass, taus, stock/horn balances).
- `hl2vru_test_equip <weapon>` — force-equip an inventory weapon (needs `sv_cheats 1` + `give`).
- `hl2vru_test_grip_info` — hands, Use lookup, last holstered, loose-weapon census.
- `hl2vru_test_melee [speed]` — direct melee call at the nearest NPC (default speed 600).
- `hl2vru_test_recoil_info` / `hl2vru_test_recoil_kick` — recoil scales and requested kick.
- `hl2vru_sight_values 1` — all 30 sight entries with computed angles.
- `hl2vru_recoil_kick_debug 1`, `hl2vru_tracer_debug 1` — kick/tracer event logs.
- `hl2vru_menu_close` — menu close without apply.
- `KEY_F1`/`KEY_F2` (DIAG, requires `sv_cheats 1`) — menu open / settings dialog open.

Release builds define none of these commands.

## 9. Build

- `build.bat` (VS 18, x86): release `/O2`, `/W0` default (override with `HL2VRU_WARN=n`,
  e.g. `HL2VRU_WARN=4` for the audit build) `[2.5]`; menu TU compiled with native `wchar_t`
  (`/Zc:wchar_t`) and all other TUs with `/Zc:wchar_t-` (required: `vgui_controls.lib` symbols
  are `unsigned short`; a unified call was verified to link-fail with LNK2001).
- `INSTALL.bat` / `Install-or-Uninstall.ps1` — install/uninstall for `hlvr`, `episodicvr`, `ep2vr`;
  keeps player cfgs, backs up replaced files.
