# HL2VRU Remake 

An independent add-on for the 2026 versions of Half-Life 2: VR Mod, Episode One, and Episode Two, inspired by [HL2VR Unleashed](https://github.com/vittorioromeo/HL2VRU).

## Features

- Weapon weight simulation, per-weapon hand offsets, and a steadier virtual stock.
- Smooth second-hand transitions, grip holstering, and universal melee while preserving normal crowbar melee.
- RPG support-grip aiming and weapon pose lock to the virtual camera while moving.
- Restored revolver recoil, a physical muzzle kick that lifts the aim (and the laser dot) when a shot leaves the barrel and settles back (`hl2vru_recoil_kick*`), and a tracer that starts at the visible muzzle.
- Optional per-weapon physical sight / visible-laser alignment. This does not add an on-screen crosshair or alter firing and hit locations.
- In-game settings menu available from the main/pause menu or `hl2vru_menu`.

The add-on is designed to leave the game's existing files, Steam Frame update, DXVK, foveated rendering, Workshop items, and Anniversary setup intact.

## Install / update / uninstall

1. Close the game.
2. Run `INSTALL.bat` to install or update. Existing `hl2vru_settings.cfg` and `hl2vru_wofs.cfg` files (including custom weapon offsets) are preserved; replaced add-on files are backed up under `%TEMP%`.
3. Run `UNINSTALL.bat` to remove the add-on. Settings files are kept.
4. After `plugin_unload hl2vru`, restart the game before loading the add-on again.

## In-game menu

Choose **HL2VRU SETTINGS** from the main or pause menu, or bind a key with `bind F7 hl2vru_menu`. Changes are live. **Apply** saves and closes the menu; **Cancel** restores the values from when the menu was opened. There is no separate Save button. The menu does not pause gameplay.

The menu entry is supplied by a `gamemenu.res` resource override under each game's `custom/hl2vru/resource` folder. This is a complete menu definition based on the current HL2VR menu, not a one-line patch. It can mask later menu changes from Steam and assumes the episode menus remain compatible. Compare the override against the current game menu after game updates; the installer backs up any existing file when replacing it.

## Physical sight / laser alignment

With the stock models the beam already runs along the barrel, so every offset starts at 0 and the add-on logs a warning if a non-zero offset is applied. Use this only when a weapon model's physical reticle and visible laser do not line up, for example with a replacement weapon model. Select the weapon in **Sight / Laser**, adjust the angles in small increments (typically 0.1 degrees), enable correction, and choose **Apply weapon**. The adjustment is live while the menu stays open, so tune as needed and press the menu's **Apply** once to save and close. Reset that weapon's correction before switching back to a differently aligned model.

All 30 weapon slots start disabled at zero. No Workshop-derived correction is silently applied to vanilla weapons. Weapons without a compatible visible laser are unchanged.

## Build from source

The source build requires Visual Studio C++ x86 tools, a Source SDK 2013 single-player source tree with x86 import libraries, and MinHook 1.3.x. These are external dependencies and are not vendored in this repository. Run `build.bat` from the repository root (or set `HL2VRU_SDK` to the SDK's `sp/src` directory and `HL2VRU_MINHOOK` to the MinHook checkout). The script discovers Visual Studio with `vswhere` and reports missing sources, headers, or libraries. A normal build updates both `out/hl2vru.dll` and the installer payload at `files/addons/hl2vru.dll`; diagnostic builds are kept separate. The PDB is generated for local debugging but is not shipped or installed.

## Manual settings

The configuration files are stored under each game's `cfg` folder:

- `Half-Life 2 VR/hlvr/cfg/hl2vru_settings.cfg`
- `Half-Life 2 VR/hlvr/cfg/hl2vru_wofs.cfg`
- Use `episodicvr` or `ep2vr` in place of `hlvr` for Episode One or Episode Two.

The menu validates values and preserves all weapon offsets. Restart the game after editing a file manually.

## Not ported from HL2VRU v0.0.7

This is an independent re-implementation for the 2026 game versions. It does not include Dual Wielding, Physical Jumping, difficulty tweaks, custom pistol/.357/shotgun ironsight textures, the v0.0.7-specific .357 trigger-speed change, or the Episode Two White Forest crash workaround. The similarly named `hlvr_virtualstock_lock_roll` option has not been independently verified for parity with v0.0.7. The current base game may already contain some upstream fixes; this add-on does not claim to re-implement them.

Do not extract HL2VRU v0.0.7 over the 2026 game; it replaces files built for an older HL2VR version. Steam's Verify Integrity does not remove extra loose files. The add-on logs `client.dll` / `server.dll` PE fingerprints and `steam.inf` build identifiers; include those lines in bug reports. The source and release are provided without a license; ask the project maintainers before redistributing or reusing the code or name.

## Quick VR check

Load a save with weapons and check weight response, two-handed aiming, RPG support-grip aim, revolver recoil and muzzle-aligned tracer, and sight/laser adjustment on a compatible replacement model. Repeat in Episode One and Episode Two. These are suggested manual checks, not claims that runtime testing has been performed.
