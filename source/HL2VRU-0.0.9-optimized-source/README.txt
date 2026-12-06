HL2VRU add-on v0.0.9
====================

For the latest Half-Life 2: VR Mod, Episode One and Episode Two.

What it does
------------
- Keeps the original HL2VR game files, Steam Frame update, DXVK, foveated rendering,
  crossbow scope, Workshop items and Anniversary setup intact.
- Restores the Unleashed features on top:
    * Weapon Weight Simulation: heavy weapons resist fast swings and turns; two hands help.
    * Virtual Stock: steadier two-handed aiming near your shoulder.
    * Per-weapon hand positions and the RPG support-grip aim.
    * Smooth second-hand grab and release transitions.
    * Grip-Holster: release grip to put the weapon away; press grip to take it back.
    * Universal Melee: hit with any weapon or bare hands; the crowbar keeps normal HL2VR melee.
    * Revolver fixes: restores the strong .357 kick and starts its bullet tracer at the
      visible muzzle instead of a few units to the side.
- Adds an in-game settings menu, reachable from "HL2VRU SETTINGS" in the main menu
  and the pause menu, with high-contrast readable text.
- Keeps the held weapon locked to the virtual camera when you jump or step, so it no
  longer lags behind, jumps ahead, or snaps back into place.
- Adds optional per-weapon physical sight / visible-laser alignment. It does not add an
  on-screen crosshair and does not change firing or hit locations. The revolver tracer
  correction is a separate fix and is on by default.

Install / update / uninstall
-----------------------------
- Close the game first.
- To install or update, double-click INSTALL.bat.
- Existing hl2vru_settings.cfg and hl2vru_wofs.cfg files are kept, including your custom
  180 weapon-offset values. A backup of replaced add-on files is created in %TEMP%.
- To remove this build, double-click UNINSTALL.bat. Your settings files are kept.
- After plugin_unload hl2vru, restart the game before loading the add-on again.

Build from source
-----------------
The source build requires Visual Studio C++ x86 tools, a Source SDK 2013 single-player
source tree with its x86 import libraries, and MinHook 1.3.x. The SDK and MinHook are
external dependencies; they are not vendored in this repository. Run build.bat from
the repository root, or set HL2VRU_SDK to the SDK's sp/src directory and HL2VRU_MINHOOK
to the MinHook checkout before running it.
The script discovers Visual Studio with vswhere, defaults to addon-src (then src), and
stops with a specific error if a required source or library is missing. Older Source
SDK headers are detected for the compatibility shims used by this build. A normal build
updates both out/hl2vru.dll and files/addons/hl2vru.dll. Diagnostic builds stay separate.
The PDB is generated for local debugging but is not shipped or installed.

In-game menu
------------
1. In the main menu or the pause menu, choose "HL2VRU SETTINGS".
   You can also bind a key: bind F7 hl2vru_menu
2. Use the tabs: General, Weight, Virtual Stock, Grip / Melee, Sight / Laser,
   Weapon Offsets and Diagnostics.
3. Changes are live. Apply saves and closes the menu; Cancel restores the values from
   when the menu was opened.
4. The menu does not pause gameplay. Close it before combat.

The menu entry is supplied by a gamemenu.res resource override under each game's
custom/hl2vru/resource folder. This is a complete menu definition based on the current
HL2VR menu, not a one-line patch. It can mask later menu changes from Steam and assumes
the episode menus remain compatible. Compare the override against each current game menu
after updates; the installer backs up any existing target file before replacing it.

Physical sight / laser alignment
--------------------------------
Use this only when a weapon model's physical reticle and visible laser do not line up.
It is intended for weapon model replacements such as Workshop item 2933406408.

1. Open Sight / Laser and select the weapon.
2. Enter small angles, normally 0.1 degree at a time. Positive "Turn beam right" moves
   the visible laser right (negative = left); positive "Raise beam" moves it up (negative =
   lower). Range: -5 to +5 degrees.
   "Move beam left" and "Move beam higher" are extra 0 to 5 degree offsets applied on top
   of the values above, so the beam can be moved left or higher without negative numbers.
3. Enable correction and choose Apply weapon. The correction is live while this menu
   remains open, so tune as needed, then press the menu's Apply once to save and close.
4. Reset the selected weapon before switching to a vanilla or differently aligned model.

All 30 weapon slots start disabled at zero. No Workshop-derived correction is silently
applied to vanilla weapons. Weapons without a compatible visible laser are unchanged.

Manual settings
---------------
The settings files are created for HL2VR, Episode One and Episode Two:
.../Half-Life 2 VR/<hlvr|episodicvr|ep2vr>/cfg/hl2vru_settings.cfg
.../Half-Life 2 VR/<hlvr|episodicvr|ep2vr>/cfg/hl2vru_wofs.cfg

The menu is preferred because it validates entries and preserves all weapon offsets.
Restart after editing the file manually.

Quick VR test
-------------
1. Start HL2VR from Steam and load a save with weapons.
2. Pistol / revolver should feel almost normal.
3. Shotgun, AR2, RPG and gravity gun should lag slightly behind fast hand movement.
   Holding with two hands should make them feel lighter and steadier.
4. Two-handed aiming near the shoulder should feel steadier.
5. RPG aim should follow the forward support grip.
6. The revolver should kick strongly and its bullet line should begin at the muzzle.
7. Test Episode One and Episode Two the same way.
8. For a replacement weapon with misaligned sights, adjust only that weapon in Sight / Laser.

Performance note
----------------
The candidate removes repeated per-pose class-name lookups and redundant work without
reducing pose fidelity, physics quality, visuals, sweep/trace behavior or VR comfort.
No specific FPS increase is claimed.

Differences from HL2VRU v0.0.7
------------------------------
This add-on is an independent re-implementation for the 2026 HL2VR, Episode One and
Episode Two. It does not contain or install files from HL2VRU v0.0.7. The following
v0.0.7 features or release-specific changes are not re-implemented by this add-on:
- Dual Wielding
- Physical Jumping (hlvr_control_physical_jump_threshold)
- Difficulty tweaks (damage inflicted/taken, bullet spread and global recoil multiplier)
- Custom pistol, .357 and shotgun ironsight textures
- The v0.0.7-specific .357 trigger-speed firing change
- The v0.0.7 Episode Two White Forest crash workaround

This fork has its own hlvr_virtualstock_lock_roll cvar, but its behavior has not been
independently verified against v0.0.7; treat that as unverified parity rather than a
claim that the option is absent. Likewise, the current base game may already include
some upstream fixes; this add-on does not claim to re-implement them.

Do not extract HL2VRU v0.0.7 over the 2026 game: it replaces files built for an older
HL2VR version. Steam's Verify integrity does not remove extra loose files left behind;
remove those files manually. The add-on logs client.dll/server.dll PE fingerprints and
steam.inf build identifiers on load; include those lines in bug reports. The source
and release are provided without a license; ask the project maintainers before
redistributing or reusing the code or name.
