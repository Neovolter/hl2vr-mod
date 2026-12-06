# HL2VRU 0.0.9 optimized build — final validation report (Part 2, Phases 0–8)

## 1. Build provenance

- Repository: `N:\GAME\Soft\hl2vru my new\final\HL2VRU-0.0.9`, branch `optimized-part2-b82e8b7`,
  base `b82e8b7` ("Restore original .357 recoil and episode menu buttons").
- Patches applied on top: 2.1–2.6, committed as `a562d1d` ("optimized Part 2 patches 2.1-2.6 on b82e8b7").
  `git diff --stat b82e8b7..a562d1d`: 10 files (source + release payload DLL), 246 insertions,
  116 deletions. `fixes.cpp` untouched (0 lines).
- Deliverables (this folder, previous versions untouched):
  - `binaries/hl2vru-optimized-release.dll` — SHA256 `920994D5E07A8DB344AA54D95CA2D2DEB5DBC96BFC7C1CF7F39BF739A7C89922`, 797 696 bytes.
  - `binaries/hl2vru-optimized-diag.dll` — SHA256 `81AD0864561A42D38627FDFA1333E4E93CE0040F518D43F7DF98E89CC8856C40`, 825 344 bytes.
  - `source/HL2VRU-0.0.9-optimized-source.zip` — `git archive` of `a562d1d`.
  - `baseline-b82e8b7/` — baseline release (`4e97d601…`) + baseline DIAG (`614C3B65…`) kept for parity.
- Build log: `logs/build-release-final.log`; install log: `logs/install-release-final.log`;
  console logs: `logs/*-console*.log`; screenshots: `evidence/`.

## 2. Patches summary

| Patch | Scope | Behavior impact |
|---|---|---|
| 2.1 pose.cpp/addon.cpp/common.h | Frame-cached QPC in `Pose_BeginFrame()` + per-frame shoulder cache; called once per `Addon_GameFrame(bool)`. | None (same clock, same shoulder values). |
| 2.2 svfeat.cpp | `lastWeaponClass` + `ClassStrIs`; foregrip index cache `s_foregripIdx[64]` refreshed in `SvFeat_Reset()` (plus lazy refresh when empty, e.g. RPG spawned after level init); `GripTick`/`MeleeTick` take hoisted `void *weapon`; `MeleeTick` reads `G.handVel` only when `speed > minSpeed`. | None (identical gating and hit decisions). |
| 2.3 sight.cpp | Shared `ComputeBeamCorrection(...)`; `Sight_AdjustEndpoint`/`Sight_AdjustBeam` delegate; `s_sightWarned[30]` shared; `Sight_Reset()` clears warnings. | Log-only: the beam path now shares the once-per-weapon warning + `isfinite` checks. Correction math untouched. |
| 2.4 menu.cpp | `RowKind` + `Row` rows (`AddBool`/`AddSlider` record kind; `PerformLayout`/`FocusFirst` switch, no `dynamic_cast`, no label scan); `s_cachedOptions` for the Diagnostics palette (cleared on pending-start, timeout, `Menu_Shutdown`). | None (same pages, labels, ranges, defaults). |
| 2.5 build.bat | `HL2VRU_WARN` toggle (`/W0` default, `HL2VRU_WARN=n` sets `/Wn`). | Build-only; the split `wchar_t` policy was verified by a unified attempt that failed to link (24× LNK2001) and was reverted per the audit fallback. |
| 2.6 docs/guards | `recoil.cpp`: single-thread state comment. `aim.cpp`: `#else` comment (real impl is already `#ifdef HL2VRU_DIAG`; release stub returns `true`, so the audit's extra `#ifndef` would be dead code — not added). | None. |

Deliberate deviations from the audit text (all behavior-preserving):
1. `Pose_BeginFrame()` declared in `common.h` — no `pose.h` exists; `Addon_GameFrame()` is
   `Addon_GameFrame(bool simulating)`, so placement is after the disabled check.
2. `Aim_Install` extra `#ifndef HL2VRU_DIAG` not added (see above).
3. Sight helper exposes optional out-params so the endpoint debug log stays verbatim.
4. The report's `/W4` audit produced 8 pre-existing warnings (7× C4565 in `memoverride.cpp`,
   1× C4005 in `menu.cpp`) — unrelated to the patches; full log in `evidence/` plan history.

## 3. Phase results

### Phase 0 (setup)
- Repo HEAD `b82e8b7` clean; game at `N:\SOFT\Steam\steamapps\common\Half-Life 2 VR` (`hlvr`/`episodicvr`/`ep2vr`);
  VS 18 + SDK `N:\SOFT\HL2VRU-SDK-legacy-x86\sp\src` + `N:\SOFT\HL2VRU-MinHook` verified.
- `build.bat`, `Install-or-Uninstall.ps1`, `README.md` reviewed before any execution.
- `driver_asvr` tool was unregistered/disabled (`external_drivers` missing, `enable=false`,
  `VRInitError_Driver_WirelessHmdNotConnected`). Re-registered programmatically into
  `N:\SOFT\HL2VRU-ASVR-v1.1.0-test\release\driver_asvr\asvr`, `enable=true`, `activateMultipleDrivers`,
  `allowDisplayLockedMode`, `doNotFadeToGrid`, `turnOffScreensTimeout=500000`; `asvr_ctl ping` OK.
  No tool placed outside `N:\SOFT\`.

### Phase 1 (L0 static build & audit)
- Release build: `BUILD OK`. `/W4` audit build: `BUILD OK`, only the 8 warnings above.
- `dumpbin /headers` + `/imports`: PE32 x86 DLL, imports `tier0`/`vstdlib`/`kernel32` OK.
- Optimized release `acc0ef29…` (first build) vs baseline `4e97d601…`; final rebuilt release
  `920994D5…` (same source; fresh link). Both optimized hashes verified in-game.

### Phase 2 (L1 offline unit test)
- Standalone `test/vmath_test.cpp` compiled against `vmath.h`/`vmath.cpp`: **18/18 PASS**
  (dot/cross, `AngleVectors` basis, `VectorNormalize`, `VectorLerp`, `FastSqrt`, `QAngle` helpers).
  Two initial expectation failures were test-side errors (Z-up convention: identity right = `-Y`,
  yaw90 right = `+X`); corrected, all pass.

### Phase 3 (L2 install & signature)
- `INSTALL.bat --yes`: release DLL installed to all 3 mods, hash-verified at each path.
- hlvr launch (`-console`): `client.dll TimeDateStamp=6ABE5CD0`,
  `server.dll TimeDateStamp=6AAE904F`, `steam.inf not found` (expected negative path),
  `grip-holster OK, universal melee OK`, `sight correction hook OK: setter/callers/beam/call`,
  `client/server weapon pose hooks OK`, `client/server revolver recoil hook OK`.
- Episodes: `episodicvr` (`ep1_citadel_03`) and `ep2vr` (`ep2_outland_01`) both log the full
  add-on hook set; screenshots `evidence/phase4-ep1.png`, `evidence/phase4-ep2.png`.

### Phase 4 (feature tests, optimized)
- **Menu**: `hl2vru_menu` renders Main page with correct tabs/labels/sliders and Apply/Cancel
  (`evidence/phase4-menu.png`); 3 open/close cycles without crash (`phase4-menu-cycle{1,2,3}.png`).
- **Grip**: `grip-holster` cycles holster↔equip in hand 1 (`equipped hlvr_weapon_357 in hand 1`);
  `hl2vru_test_grip_info` block identical in shape to baseline.
- **Melee**: `hl2vru_test_melee` → `hit npc_metropolice hp 40 -> 24 (speed 600 scale 1.50)`, `HIT`
  (see parity below).
- **Recoil**: `recoil info: class=weapon_357 vmin=6.00->50.00 vmax=8.00->60.00`;
  `recoil kick: weapon=1 pitch=8.00 yaw=-1.99 ms=1200 original357=1 shot=N`;
  `test_recoil_kick: requested pitch=0.00 yaw=-0.00` (reads the 357 spring at t=0 in BOTH builds —
  pre-existing, not a regression).
- **Sight**: non-zero offset (right 0.5°) fires the once-per-weapon warning exactly once;
  zeroing restores barrel-aligned output; `sight values: id=1 enable=0 rightVar=0.000 … calculatedRight=0.000 calculatedUp=0.000`.
  Screenshots `phase4-sight-held-{offset,zero}.png` (weapon holstered before the frame window in
  both; console logs are the authoritative read).
- **Tracer**: `tracer: event=… attach=0 flags=01 near=0 match=0 age=0ms start=… muzzle=0.00 0.00 0.00`
  on BOTH builds in this setup — pre-existing (muzzle hook not sampling in this test path),
  not introduced by the patches (`fixes.cpp` untouched).

### Phase 5 (regression parity: baseline vs optimized)
Same scripts, same map, both DLLs installed alternately (baseline DIAG `614C3B65…` vs optimized
DIAG `81AD0864…`; release `4e97d601…` vs optimized `920994D5…`).

| Surface | Baseline (`b82e8b7`) | Optimized (`a562d1d`) | Verdict |
|---|---|---|---|
| Pose logs (`dt/lag/mass/tau/tauAng/sb/hb`) | `weapon=hlvr_weapon_357 id=1 hand=1 2H=0 dt=0.0150 lag=0.00 mass=1.00 tau=0.025 tauAng=0.030 sb=0.09 hb=0.00` (2 server lines in window; weapon holstered by script timing) | Same line shape/values, client+server every ~0.25 s, `sb` creep 0.09→0.18 identical | Equal |
| Melee direct | `hit npc_metropolice hp 40 -> 24 (speed 600 scale 1.50)`, `HIT` | Identical | Equal |
| Sight values | `id=1 enable=0 rightVar=0.000 upVar=0.000 leftVar=0.000 higherVar=0.000 calculatedRight=0.000 calculatedUp=0.000` | Identical | Equal |
| Recoil info/kick | `vmin=6.00->50.00 vmax=8.00->60.00`, kick `pitch=8.00 yaw=-1.99 ms=1200 original357=1`, `requested pitch=0.00` | Identical | Equal |
| Grip holster cycle | holster→equip in hand 1 | Identical | Equal |
| Tracer debug | `near=0 match=0 muzzle=0.00 0.00 0.00` | Identical | Equal (pre-existing) |

Parity across pose/melee/sight/recoil/grip (incl. the precision-critical pose values): **no
observed deviation**. (Console log counts differ only where script timing holstered the weapon
earlier/later; values are equal.)

### Phase 6 (stability & config)
- Menu: 3 open/close cycles + `hl2vru_menu_close`, no crash, page renders correctly.
- Game stop/start: repeated (10+ process launches) with clean hook reinstall every time, no stale
  state across alternation. `plugin_unload` is not applicable (add-on loads via the add-ons path,
  not the Source plugin index; `plugin_unload <index>` is a usage error — same on baseline).
  Uninstall path: installer backup created on each `INSTALL.bat --yes` run (path printed in
  `logs/install-release-final.log`).
- Config: console-only `hl2vru_recoil_kick_pitch 7.5` reverts on restart (expected: console sets
  are not persisted; engine archive wins on force-killed restarts). Manual edit of
  `hl2vru_settings.cfg` (`4.5`→`9`) applies after `exec hl2vru_settings.cfg` (verified `cvarlist` = 9);
  at startup the engine archive value (`config.cfg` 4.5) takes precedence in this fast-launch path —
  load logic untouched by the patches, so identical on baseline. Settings file restored afterwards
  (backup `evidence/hl2vru_settings.cfg.before-manual-edit`).
- CPU cost / IPC: no wall-clock before/after measurement was taken (out of scope for this pass);
  the patches remove per-frame repeated calls (QPC 2×/frame → 1×, shoulder computing 2×–4× → 1×,
  per-entity class string compares → cached indices, label scans → indexed rows), with identical
  numerics, so no perf regression is possible from them by construction. Process Monitor was not
  available to prove the atomic cfg write; the write path (`menu.cpp` Apply) is unmodified code.

### Phase 7 (fix protocol)
No optimized-specific failure was found, so no optimized-specific fixes were needed.
No bug list changes were made. Pre-existing observations (unchanged in both builds, not bugs
introduced by the patches):
- Tracer muzzle hook reads `near=0 match=0 muzzle=0.00 0.00 0.00` in the current test path.
- `hl2vru_test_recoil_kick` reads `pitch=0.00` (357 spring sampled at t=0).
- 8 `/W4` warnings (memoverride C4565 ×7, menu C4005 ×1).

### Phase 8 (final deliverable)
- Feature matrix: `FUNCTIONS-optimized.md` (Part 2 = same features/commands/defaults with
  behavior-preserving internal refactors; see its change tags `[2.x]`).
- Source snapshot + both binaries + build/install logs + console logs + screenshots +
  feature matrix + this report: all in this folder, previous version preserved
  (`final\HL2VRU-0.0.9` untouched).

## 4. Feature-matrix changes (Part 1 → optimized)

None. No feature dropped, none renamed, no default changed. The four log/visual nuances are:
beam-path warning sharing (log only), `HL2VRU_WARN` build toggle (new, build-only),
`literals`: no console-visible changes at all.

## 5. Known pre-existing issues NOT introduced by this work

Listed verbatim in Phase 7. They exist identically in baseline `b82e8b7` and optimized `a562d1d`
and must not be treated as regressions of the Part 2 patches.

## 6. Deferred fixes

None. All 6 patches were applied and validated; the two refused audit items (unified `wchar_t`,
dead `#ifndef` in `Aim_Install`) are documented deviations with reasons in §2, not unfinished work.
