# overkill-vr

Plays *The Typing of the Dead: Overkill* (Steam) in a PC VR headset, started as *The House of the Dead: Overkill*:
you shoot instead of type. Non-commercial fan project; you need your own copy of the game. No game file is changed:
a `d3d9.dll` beside the game draws each frame once per eye and passes your hands on as the light gun.

Made for a Vive Pro 2 with Valve Index controllers, through OpenXR (SteamVR).

**State:** played on a Vive Pro 2 at 90 Hz; the newest features (VR options menu, realistic reload, shells, flashes,
laser) have only been tried with a simulated headset.

![Aiming the magnum in the first level](docs/play.jpg)

## Install and play

1. Run `overkill-vr-setup.exe`. It finds the game through Steam. It stops if another mod already uses `d3d9.dll`.
2. Start SteamVR.
3. Start *House of the Dead Overkill VR* from the desktop or the Start menu. A loading screen stays
   up for about 20 seconds, then the House of the Dead menu opens; the
   Start menu also has a shortcut for each of the nine levels.

Without a headset the game stays flat. While the mod is installed, starting the game from Steam uses the headset as
well. To take it out, uninstall it in Windows settings; your VR settings go with it.

## Build

```powershell
scripts\make_installer.ps1   # dist\overkill-vr-setup.exe; needs Visual Studio with C++ and Inno Setup 6
```

While developing: `scripts\build.ps1`, `scripts\install.ps1` (`-Remove` takes it out) and `scripts\play.ps1 -Level 1`.

Levels are in 3D around you. Cutscenes, menus and the pause screen appear on a cinema screen.

## VR options

**B on the free hand** (the left one, usually) opens them at any time; the first time they open by themselves. Holding
both sticks in for a second works too.

![The VR options, with the pointer on the crosshair setting](docs/options.jpg)

| Option | Choices |
| --- | --- |
| Reload | Arcade, Realistic |
| Crosshair | Normal (the game's own), On the target, Laser pointer, Off |
| Muzzle flash | On, Off |
| Gun hand | Left, Right, The one that fires |
| Steady camera | On, Off: takes out the shaking when you are hit, the swaying and the bounce of every step, and softens sudden turns |
| Belt height | where fresh magazines hang |
| In-game display distance | 2 to 12 m |
| Menu and display resolution | 1080p, 1440p (from the next start) |
| Vibration | On, Off |
| Controls | any action on any button |

With every crosshair but Normal, a shot goes exactly where the barrel points, however near or far that is.

## Reloading

- **Arcade**: aim outside the game's picture and press *fire* or *reload*.
- **Realistic**: *reload* drops the magazine. Take a new one from your belt with the other hand (*grab*), before or after
  that, and bring it near the grip: it snaps in. If you shot it empty the slide is locked back: grab it, pull and let go. A round left in the chamber can
  still be fired, and needs no cocking.

  The two shotguns have no magazine: take single shells from your belt and push them in under the gun, at any time and as
  many as fit. A hand that stays closed takes the next one when it is back at the belt. Shot empty, the pump shotgun wants its
  pump, the automatic one its handle, pulled back and let go once.

![Taking a shell from the belt for the automatic shotgun](docs/reload.jpg)

The magnum, machine pistol and assault rifle have magazines. The hand cannon (a revolver) and the crossbow always reload the
arcade way. The minigun never needs reloading.

## Controls

Every action can be put on any button of either controller: VR options, Controls. If the button is taken, the two
actions swap. *Gun hand* follows left-handed players.

| Action | Usual button |
| --- | --- |
| Fire, click in menus, arcade reload when aiming off screen | Gun hand, trigger |
| Reload / drop magazine | Gun hand, A |
| Change weapon | Gun hand, stick up |
| Pause, one step back in menus (Escape) | Gun hand, B |
| Grab magazine or slide | Free hand, grip or trigger |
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
| `screen_height` | 1080 | lines of the menus, cutscenes and in-game display, until chosen in the VR options |
| `overlap` | 1 | shows each picture one frame later, so that heavy scenes run faster; 0 for the least delay |
| `units_per_metre` | 100 | size of the world; more makes it look smaller |
| `hud_distance` | 6 | metres |
| `cinema` | 0 | 1 always the cinema screen, 2 never |

The mod follows the rate of the headset; the log says which (`headset runs at`). On a Vive Pro 2 the VIVE software
sets it. With an RTX 3080 and a Ryzen 7 5800X, at 2368x2368 per eye and with a simulated headset, the opening scenes of
all nine levels run at 130 fps or more without a limit. Single frames can still take longer when the game loads something or
another program is busy. If it stays slow, lower `eye_max`.

## Models

All made for this mod, nothing is taken from the game. Rendered in Blender (the laser and crosshair are not shown):

| ![Magnum](docs/models/magnum.jpg)<br>Magnum | ![Gold magnum](docs/models/gold_magnum.jpg)<br>Gold magnum | ![Hand cannon](docs/models/hand_cannon.jpg)<br>Hand cannon |
| :---: | :---: | :---: |
| ![Pump shotgun](docs/models/pump_shotgun.jpg)<br>Pump shotgun | ![Automatic shotgun](docs/models/auto_shotgun.jpg)<br>Automatic shotgun | ![Machine pistol](docs/models/machine_pistol.jpg)<br>Machine pistol |
| ![Assault rifle](docs/models/assault_rifle.jpg)<br>Assault rifle | ![Minigun](docs/models/minigun.jpg)<br>Minigun | ![Crossbow](docs/models/crossbow.jpg)<br>Crossbow |
| ![Gloves](docs/models/glove_left.jpg)<br>Gloves | ![Empty cases](docs/models/casings.jpg)<br>Empty cases | ![Muzzle flashes](docs/models/flash.jpg)<br>Muzzle flashes |

`assets\blender\weapons.py` builds them by script: nine weapons, two gloves, empty cases, muzzle flashes, laser and
crosshair. The `.blend` files are beside it; `export_weapons.py` writes the `assets\weapons\*.owm` files the mod loads and
`pictures.py` renders the pictures above. The reload sounds were generated
with Stable Audio 3 Medium (Stability AI Community License) and cut by `tools\make_sounds.py`.

## Tests

- `record=<ffmpeg.exe>` (a test setting, with `eye_size=1920 sim_hz=60`) films what the player sees, without sound, to
  `out\film.mp4`; `player=1` lets a script aim, shoot and reload. `tools\flicker.py out\film.mp4` lists pictures that
  differ from both neighbours, and black holes in the scenery.
- `scripts\test.ps1`: reload logic and stereo maths, without the game. It also runs `tests\test_installer.ps1` if
  the installer has been built: installs into a mock game folder and out again.
- `tools\run_test.ps1`: runs the game hidden, silent and with a simulated headset; pictures and log go to `out\`.
- `scripts\build_fake_runtime.ps1`, then `run_test.ps1 -Settings 'vr=1 runtime=<repo>\build\fake_runtime.dll'`: the real
  OpenXR code against a stand-in for SteamVR; `build\fake_runtime.log` lists broken rules and stand-stills.
- `tools\play_test.ps1 'reload magnum' -Settings 'reload=1'`: simulated hands play a scene (`reload <weapon>`,
  `empty <weapon> <shots>`, `early <weapon> <shots>`, `shoot <shots>`, `point`, `pause`, `menu`). `effect_time=10` slows down flash, slide and cases.
- `tools\fps_test.ps1 -Level 5 -Hz 120`: frame rate and game speed, with a log of what else uses the graphics card.
