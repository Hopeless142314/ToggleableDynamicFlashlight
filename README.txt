Toggleable Dynamic Flashlight | Beta 8
BioShock 2 Remastered | Steam Legacy build 27329463 | x86

INSTALL
1. Close the game. Install an x86 ASI loader if needed. The development setup
   uses Ultimate ASI Loader as winmm.dll beside Bioshock2HD.exe.
2. Remove VisorMod.asi and FlashlightSaveFix.asi if present. This plugin
   includes the attachment repair. Keep your old INI as a backup.
3. Copy the Build folder into the game directory. Check that
   ToggleableDynamicFlashlight.asi and ToggleableDynamicFlashlight.ini
   are in Build\Final beside Bioshock2HD.exe.
4. Load a save, wait a second and press H to switch the light off or on.

CONTROLS
To change H, set ToggleKey in ToggleableDynamicFlashlight.ini to a free
letter from A to Z. Use the key on its own, without Ctrl, Alt or Shift.
The plugin reads the game's [Default] bindings once during gameplay.
It skips occupied or missing keys. Check the log if the key does nothing.
If you change controls in the game, restart so the plugin can check again.

Existing AddFlashlight bindings remain active. To use only your existing
binding, set ToggleKey=Off. The plugin never writes to User.ini.

The lamp starts on. Amber indicates exploration, green indicates a nearby
Little Sister and red takes priority during combat. Color changes are silent
unless you set FilterSound=1. Restart after editing the plugin INI.

COLOR CHANGE SOUNDS
Set FilterSound=1 in [Visor]. GameSound selects a built-in effect.
Try GameSound=Lever_Up.wav or GameSound=PLYR_SFX_Headlight_Off.wav.
See the INI for all seven choices. These names refer to game events.
You do not need to extract any files.

To use your own sound, put a short PCM WAV beside the ASI and enter
its filename, for example CustomSound=Click.wav. Leave CustomSound empty
to use GameSound. If the WAV cannot play, the game sound takes over.
FilterVolume affects only color changes. Restart after editing the INI.

COMBAT
Aiming at an enemy alone should no longer trigger red. The plugin checks
your attack input or damage to the target alongside the game combat state.
For incoming threats it checks whether the same enemy can see you and is
pursuing an attack across two samples. A matching hit can confirm it sooner.
The light can still turn red during an attack windup, before a shot lands.

UPGRADING
Copy preferred values from your old [Visor] section into the new INI.
FilterUseUp and FilterClicks are obsolete. VisorDown.wav and VisorUp.wav
are no longer used. Beta 2 through 7 users can replace just the ASI and keep their INI.

SOFT BEAM
The ASI includes a compressed 2048 x 2048 neutral projector with a broad, bright center.
The plugin follows the active lamp and substitutes its shader view at draw
time. Stock 1024 x 1024 projectors are eligible. Lights sharing that view
may also change. No TFC installation is needed.
Set SoftBeam=0 under [Visor] and restart to disable the hook.
Check the log for "Soft Beam bound 2048" to confirm the new view was bound.

LOGGING
Logging=1 under [Visor] starts a new log when the game launches.
Loading a save keeps the current log. Copy the file before restarting
if you want to share a report. Logging=0 leaves existing logs untouched.
Restart after changing the setting.

COMPATIBILITY AND HELP
This beta targets one executable. The new sound settings still need gameplay testing.
Other plugins that replace the same script handler, flashlight class or
rendering calls may interfere. Try SpecialMeshLighting=0 for visual issues.
If the light fails, check ToggleableDynamicFlashlight.log in Build\Final.
Report the game build, installed mods, location and steps to reproduce.

REMOVE
Switch the lamp off before saving to avoid leaving an attached light.
Exit the game, remove this plugin's ASI, INI and log, and undo any manual
AddFlashlight binding you no longer want. Keep shared loader files if other plugins use them.
