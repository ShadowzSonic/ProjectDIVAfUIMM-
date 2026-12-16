# ProjectDIVAfUIMM-

**fENG SHUI · DIVA f Song Select v1.5.6** by **ShadowzSonic**

A Windows UI mod for Hatsune Miku Project DIVA Mega Mix+. It changes song selection and setup, and adds a DIVA f-style gameplay HUD and pause menu for New Classics Console charts. New Classics handles the notes.

## Build from source

Use Visual Studio 2022 or Build Tools with Desktop development with C++, the x64 MSVC toolchain and a Windows SDK. From PowerShell at the repository root, run

```powershell
.\build.cmd
.\build\check.cmd
```

The first command produces `build\DivaFSongSelect.dll`. The second runs standalone checks for menu navigation, jackets, the camera, HUD and pause behavior. The checked-in tables and tests in `build` are required. Keep that folder when cleaning build outputs.

## Use the rebuilt plugin

This source targets Steam Mega Mix+ 1.04 (build 11004484) and [DIVA Mod Loader](https://github.com/blueskythlikesclouds/DivaModLoader). Use the matching v1.5.6 mod package for the artwork and audio. Close the game and back up the installed DLL. Copy the compiled DLL into `mods\DIVA f Song Select` and rename it to `DivaFSongSelect-1.5.6.dll` to match `mod\config.toml`.

Use Arcade mode with the Mega Mix UI. F8 toggles the skin. For the gameplay HUD and pause menu, use [New Classics](https://github.com/mrcloverthecoder/nc) 1.2.0 with Console style selected.

## Source layout

- `src/skin.cpp` is the plugin entry point. Its includes implement the screens and gameplay drawing.
- `build/` contains the cast index, glyph metrics, grade animation tables and test programs.
- `tools/` contains optional import scripts for local game data. Compiling the plugin requires no game files.
- `mod/config.toml` contains the release metadata and loader settings.

## Release verification

The SHA-256 of the distributed v1.5.6 DLL is `3C46BA5E3A73264D881D5A5972CE9D59BB975D5F2689E8EA8B5BAB25B6895A1B`. Local builds can differ due to compiler versions and linker timestamps.

## Credits

Mod by ShadowzSonic. Original game and artwork by SEGA and the respective rights holders, including Crypton Future Media. Thanks to the developers of DIVA Mod Loader, New Classics, [MMPlusMods](https://github.com/korenkonder/MMPlusMods) and [MikuMikuLibrary](https://github.com/blueskythlikesclouds/MikuMikuLibrary).
