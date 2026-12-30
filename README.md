# Toggleable Dynamic Flashlight

A 32-bit ASI plugin for **BioShock 2 Remastered, Steam Legacy build 27329463**.

This is a **vibecode** project. GPT wrote the code through OpenAI Codex. I tested the mod in Rapture and used what I saw in-game to guide each revision.

Press **H** to switch Delta's headlight on or off. The beam turns green near a Little Sister, red in a fight and amber when things quiet down. You can change the colors, choose a different key or turn the light off and let Rapture stay dark.

## Playing

Use an x86 ASI loader. Place ToggleableDynamicFlashlight.asi and [its settings file](ToggleableDynamicFlashlight.ini) in `Build\Final` beside `Bioshock2HD.exe`. See [the installation notes](README.txt) for upgrades, compatibility and removal.

Color changes are silent by default. To try the game's lever sound, edit the existing entries under `[Visor]`.

```ini
FilterSound=1
GameSound=Lever_Up.wav
CustomSound=
FilterVolume=0.50
```

For your own click, put a short PCM WAV beside the ASI and set `CustomSound=Click.wav`. The built-in sounds use FMOD events from the installed game. The plugin does not ship game audio.

## Building from source

On Windows, install Visual Studio or Build Tools with Desktop development with C++, the x86 MSVC tools and a Windows SDK. Install Python 3 with NumPy and Pillow. Run these commands in PowerShell from the repository root.

```powershell
python -m pip install numpy "Pillow>=11.3"
.\build.ps1
```

The script uses vswhere to locate MSVC. Pass `-VcVars32` with the path to vcvars32.bat to choose a toolchain. It generates the projector, builds the plugin and runs the unit tests. The resulting ASI and INI go in `Build\Final` inside this repository. No game installation is needed for that build.

For the optional FMOD and Direct3D tests, point the script at your own Legacy installation.

```powershell
.\build.ps1 -GameRoot "D:\SteamLibrary\steamapps\common\BioShock 2 Remastered"
```

The audio test uses FMOD's no-sound output. The graphics test reads back all ten mip levels using WARP. Neither test launches the game.

## Where to start

- [Visor.inl](VisorMod/Visor.inl) handles colors, threat detection, switching and attachment alignment.
- [FilterAudio.inl](VisorMod/FilterAudio.inl) maps the seven built-in choices and plays a custom WAV through the game's FMOD system.
- [Beam.inl](VisorMod/Beam.inl) and [build_beam.py](VisorMod/build_beam.py) implement the optional procedural projector. [SpecialLight.inl](VisorMod/SpecialLight.inl) handles certain doors and props.
- [FlashlightSaveFix.cpp](FlashlightSaveFix/FlashlightSaveFix.cpp) handles the game script dispatch and recovers duplicate or detached lights. It is compiled into the same ASI.

The game offsets and call signatures are specific to this executable. Keep the compatibility checks in place when experimenting with other builds.

## License

[MIT](LICENSE). Feel free to fork, modify and redistribute the plugin with the license notice. The game, ASI loader and third-party mods are separate projects.
