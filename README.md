# overkill-vr

Plays *The Typing of the Dead: Overkill* (Steam) in a PC VR headset, started as *The House of the Dead: Overkill*:
you shoot instead of type. Non-commercial fan project; you need your own copy of the game. No game file is changed:
a `d3d9.dll` beside the game draws each frame once per eye and passes your hands on as the light gun.

Made for a Vive Pro 2 with Valve Index controllers, through OpenXR (SteamVR).

**State:** everything below was tested with a simulated headset. It has not been run on a real one yet.

## Install and play

1. Run `overkill-vr-setup.exe`. It finds the game through Steam. It stops if another mod already uses `d3d9.dll`.
2. Start SteamVR.
3. Start *House of the Dead Overkill VR* from the desktop or the Start menu. It opens the House of the Dead menu; the
   Start menu also has a shortcut for each of the nine levels.

Without a headset the game stays flat. While the mod is installed, starting the game from Steam uses the headset as
well. To take it out, uninstall it in Windows settings; your VR settings go with it.

## Build

```powershell
scripts\make_installer.ps1   # dist\overkill-vr-setup.exe; needs Visual Studio with C++ and Inno Setup 6
```

While developing: `scripts\build.ps1`, `scripts\install.ps1` (`-Remove` takes it out) and `scripts\play.ps1 -Level 1`.

Levels are in 3D around you. Cutscenes, menus and the pause screen appear on a cinema screen.

## Reloading

Choose the mode in the VR options (B on the free hand).

- **Point off screen** (as in the arcade): aim outside the game's picture and press *reload* or *fire*.
- **By hand**: *reload* drops the magazine. Take a new one from your belt with the other hand (*grab*), push it into
  the gun, and if the gun was empty, grab the slide or bolt, pull it back and let go. A round left in the chamber can
  still be fired, and needs no cocking.

The magnum, automatic shotgun, machine pistol and assault rifle have magazines. The hand cannon (a revolver), pump
shotgun and crossbow do not, so they always reload the first way. The minigun never needs reloading.

## Controls

Every action can be put on any button of either controller: VR options, Controls. If the button is taken, the two
actions swap. *Gun hand* follows left-handed players.

| Action | Usual button |
| --- | --- |
| Fire | Gun hand, trigger |
| Reload / drop magazine | Gun hand, A |
| Change weapon | Gun hand, stick up |
| Pause | Gun hand, B |
| Grab magazine or slide | Free hand, grip |
| Grenade | Free hand, trigger |
| Skip scene | Free hand, A |
| VR options | Free hand, B |
| Recentre view | Free hand, hold the stick in |

Holding both sticks in for a second always opens the VR options, whatever the buttons are set to. Choices are kept in
`overkill_vr\controls.ini` in the game folder.

## Settings

`overkill_vr.ini` in the game folder, section `[overkill_vr]`:

| Setting | Default | Meaning |
| --- | --- | --- |
| `vr` | 1 | 0 plays flat |
| `eye_max` | 2448 | largest picture per eye, in pixels; lower it if the frame rate drops |
| `eye_scale` | 1 | factor on the size SteamVR recommends |
| `rate` | 90 | rate to ask the headset for, in Hz, if it lets programs choose; 0 does not ask |
| `screen_height` | 1440 | lines of the menus, cutscenes and in-game display (the game itself has 1080) |
| `overlap` | 1 | shows each picture one frame later, so that heavy scenes reach 120 fps; 0 for the least delay |
| `units_per_metre` | 100 | size of the world; more makes it look smaller |
| `hud_distance` | 6 | metres |
| `cinema` | 0 | 1 always the cinema screen, 2 never |

The mod follows the rate of the headset; the log says which (`headset runs at`). On a Vive Pro 2 the VIVE software sets it. With an RTX 3080 and 2448x2448 per eye, levels 1, 4, 5, 6 and 7 ran at 120 fps
in the simulator, with short dips; the others were only tried at 90. Other programs that use the graphics card or the
processor can halve that. If it stays slow, lower `eye_max`.

## Weapons

Eleven original models (nine weapons, two gloves) are built by script in Blender: `assets\blender\weapons.py`, exported
to `assets\weapons\*.owm` by `export_weapons.py`. The sounds come from `tools\make_sounds.py`.

## Tests

- `scripts\test.ps1`: reload logic and stereo maths, without the game. It also runs `tests\test_installer.ps1` if
  the installer has been built: installs into a mock game folder and out again.
- `tools\run_test.ps1`: runs the game hidden, silent and with a simulated headset; pictures and log go to `out\`.
- `tools\play_test.ps1 'reload magnum' -Settings 'reload=1'`: simulated hands play a scene (`reload <weapon>`,
  `point`, `pause`, `menu`).
- `tools\fps_test.ps1 -Level 5 -Hz 120`: frame rate and game speed, with a log of what else uses the graphics card.
