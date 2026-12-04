# This mod was inspired by Vittorioromeo's HL2VR Unleashed (https://github.com/vittorioromeo/HL2VRU) 

# ==========================

# 

# For the 2026 year version of Half-Life 2: VR Mod, Episode One and Episode Two.

# 

# What it does

# \------------

# \- Keeps the original HL2VR game files, Steam Frame update, DXVK, foveated rendering,

# &#x20; crossbow scope, Workshop items and Anniversary setup intact.

# \- Restores the Unleashed features on top:

# &#x20;   \* Weapon Weight Simulation: heavy weapons resist fast swings and turns; two hands help.

# &#x20;   \* Virtual Stock: steadier two-handed aiming near your shoulder.

# &#x20;   \* Per-weapon hand positions and the RPG support-grip aim.

# &#x20;   \* Smooth second-hand grab and release transitions.

# &#x20;   \* Grip-Holster: release grip to put the weapon away; press grip to take it back.

# &#x20;   \* Universal Melee: hit with any weapon or bare hands; the crowbar keeps normal HL2VR melee.

# &#x20;   \* Revolver fixes: restores the strong .357 kick and starts its bullet tracer at the

# &#x20;     visible muzzle instead of a few units to the side.

# \- Adds an in-game settings menu, reachable from "HL2VRU SETTINGS" in the main menu

# &#x20; and the pause menu, with high-contrast readable text.

# \- Keeps the held weapon locked to the virtual camera when you jump or step, so it no

# &#x20; longer lags behind, jumps ahead, or snaps back into place.

# \- Adds optional per-weapon physical sight / visible-laser alignment. It does not add an

# &#x20; on-screen crosshair and does not change firing or hit locations. The revolver tracer

# &#x20; correction is a separate fix and is on by default.

# 

# Install / update / uninstall

# \-----------------------------

# \- Close the game first.

# \- To install or update, double-click INSTALL.bat.

# \- Existing hl2vru\_settings.cfg and hl2vru\_wofs.cfg files are kept, including your custom

# &#x20; 180 weapon-offset values. A backup of replaced add-on files is created in %TEMP%.

# \- To remove this build, double-click UNINSTALL.bat. Your settings files are kept.

# \- After plugin\_unload hl2vru, restart the game before loading the add-on again.

# 

# In-game menu

# \------------

# 1\. In the main menu or the pause menu, choose "HL2VRU SETTINGS".

# &#x20;  You can also bind a key: bind F7 hl2vru\_menu

# 2\. Use the tabs: General, Weight, Virtual Stock, Grip / Melee, Sight / Laser,

# &#x20;  Weapon Offsets and Diagnostics.

# 3\. Changes are live. Apply saves them without closing; Save saves and closes; Cancel

# &#x20;  restores the values from when the menu was opened.

# 4\. The menu does not pause gameplay. Close it before combat.

# 

# The menu entry is supplied by a small resource override in

# hlvr\\custom\\hl2vru\\resource\\gamemenu.res (and the same folder for Episode One and

# Episode Two). It only adds the HL2VRU SETTINGS entry; the base game files are not

# changed. The installer backs up any existing file before replacing it.

# 

# Physical sight / laser alignment

# \--------------------------------

# Use this only when a weapon model's physical reticle and visible laser do not line up.

# It is intended for weapon model replacements such as Workshop item 2933406408.

# 

# 1\. Open Sight / Laser and select the weapon.

# 2\. Enter small angles, normally 0.1 degree at a time. Positive "Turn beam right" moves

# &#x20;  the visible laser right (negative = left); positive "Raise beam" moves it up (negative =

# &#x20;  lower). Range: -5 to +5 degrees.

# &#x20;  "Move beam left" and "Move beam higher" are extra 0 to 5 degree offsets applied on top

# &#x20;  of the values above, so the beam can be moved left or higher without negative numbers.

# 3\. Enable correction, choose Apply weapon, check the physical reticle in VR, then save.

# 4\. Reset the selected weapon before switching to a vanilla or differently aligned model.

# 

# All 30 weapon slots start disabled at zero. No Workshop-derived correction is silently

# applied to vanilla weapons. Weapons without a compatible visible laser are unchanged.

# 

# Manual settings

# \---------------

# The settings files are created for HL2VR, Episode One and Episode Two:

# ...\\Half-Life 2 VR\\<hlvr|episodicvr|ep2vr>\\cfg\\hl2vru\_settings.cfg

# ...\\Half-Life 2 VR\\<hlvr|episodicvr|ep2vr>\\cfg\\hl2vru\_wofs.cfg

# 

# The menu is preferred because it validates entries and preserves all weapon offsets.

# Restart after editing the file manually.

# 

# Quick VR test

# \-------------

# 1\. Start HL2VR from Steam and load a save with weapons.

# 2\. Pistol / revolver should feel almost normal.

# 3\. Shotgun, AR2, RPG and gravity gun should lag slightly behind fast hand movement.

# &#x20;  Holding with two hands should make them feel lighter and steadier.

# 4\. Two-handed aiming near the shoulder should feel steadier.

# 5\. RPG aim should follow the forward support grip.

# 6\. The revolver should kick strongly and its bullet line should begin at the muzzle.

# 7\. Test Episode One and Episode Two the same way.

# 8\. For a replacement weapon with misaligned sights, adjust only that weapon in Sight / Laser.

# 

# Performance note

# \----------------

# The candidate removes repeated per-pose class-name lookups and redundant work without

# reducing pose fidelity, physics quality, visuals, sweep/trace behavior or VR comfort.

# No specific FPS increase is claimed.

# 

