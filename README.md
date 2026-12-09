# VI-Stance

**Independent front/rear ride height and track width for GTA VI, powered by VISE.**

VI-Stance is a Windows x64 C++ plugin for [VISE](https://github.com/letilav0/VISE).
It adjusts the currently used four-wheel vehicle and saves settings by
**model + license plate**. Inspired by VStancer's tuning workflow; this is a
separate implementation, not a GTA V plugin port.

## Experimental release

The first release is **v0.3.1-alpha.1**. The plugin reports `0.3.1-lab` internally.

- Four offline test suites pass: profile storage/migration, selection lifetime,
  geometry math, and plugin ABI/menu lifecycle.
- The earlier symmetric prototype was tested in-game on one SUV, including
  height/width changes, restoring original values, saving and reloading.
- The current independent-axle version loaded its menu in-game, but a full live
  asymmetric-vehicle test is **not yet complete**. The last attempt was stopped
  by a VISE vehicle-spawning/native fault. This is not a claim of broad vehicle
  compatibility or a long driving stability test.

## Features

- Independent **front ride height** and **rear ride height**.
- Independent **front track width** and **rear track width**.
- 5 mm adjustment steps, bounded to -100 through +100 mm per setting.
- Profiles keyed by the model's 64-bit identifier and normalized license plate.
- Automatic profile loading when entering the vehicle.
- Save, reload, reset all four adjustments, and delete profile actions.
- English menu, tooltips, messages and documentation.
- Legacy symmetric profiles remain readable without automatic file rewriting.

**Track width is the total axle change:** +20 mm moves each wheel outward by
10 mm on that axle. Front settings do not intentionally change rear settings,
and vice versa. Heights are offsets from the captured vehicle baseline.

## Requirements

- Windows x64.
- GTA VI Xbox Series build **1.0.2.1**, through a compatible runner.
- [VISE v0.3.2](https://github.com/letilav0/VISE/releases/tag/v0.3.2), ABI 1.1,
  with **VISE Menu** enabled.
- Development and initial testing used a Larp 1.3.0-rc.1 MNK setup. Other runners
  and game builds have not been validated by this project.

No game files, runner executable, VISE runtime, NVIDIA files, caches, personal
profiles, or game memory captures are distributed here.

## Install

1. Install VISE and VISE Menu from their official release.
2. Close the game.
3. Download `VI-Stance-v0.3.1-alpha.1-windows-x64.zip` from this repository's
   [Releases](https://github.com/embrayage/VI-Stance/releases).
4. Extract it into the **runner executable's directory**. On a normal Larp
   installation, that is `Larp/bin/`, where `larp.exe` is located.

The resulting layout should include:

```text
Larp/bin/
  larp.exe
  xinput1_4.dll          # installed by VISE
  vise_core.dll         # installed by VISE
  plugins/
    vise-menu.asi       # installed by VISE
    vi-stance.asi
```

Do **not** put the plugin in the raw game/archive directory. Do not copy the
development test fixture named `vise-menu.asi` from a build folder: use the real
VISE Menu from VISE's release. The downloadable VI-Stance archive contains our
`plugins/vi-stance.asi` plus documentation under `plugins/vi-stance/`, not that
fixture. It does not overwrite the runner's documentation or VISE's menu.

VI-Stance does not change keyboard/mouse bindings. If the runner already supplies
MNK input, VISE's separate MNK plugin is not required by VI-Stance.

## Use

1. Enter an existing four-wheel car.
2. Press **F4** or **Insert**.
3. Open **Extensions & Custom Menus → VI-Stance - prototype**.
4. Use the front/rear height and track-width actions.
5. Select **Save this vehicle's profile** to keep the four values.

The summary row uses **H** = height, **T** = track width, **F** = front,
and **R** = rear. Its description identifies the plate and application status.

**Reset all four adjustments** restores zero offsets without deleting the saved
profile. **Delete profile** removes that car's saved settings and resets it.
When leaving the vehicle, original captured values are restored if its object
is still valid; the profile applies again on re-entry.

## Profiles

Profiles are stored relative to the installed plugin:

```text
plugins/vi-stance/profiles/<model-hex>__<plate-hex>.ini
```

Plate matching is case-insensitive after normalization. Leading/trailing spaces
are trimmed; internal spaces remain significant. Empty or unreadable plates do
not fall back to a model-wide profile. See [docs/profiles.md](docs/profiles.md).

## Limits

- Only the exact `1.0.2.1` layout and recognized four-wheel bindings are supported.
- The game's native lowered-suspension mode takes priority.
- No camber, wheel-size adjustment, or global/shared handling edits.
- Only the currently used car is adjusted; this is not a world-wide NPC tuner.
- Extreme settings may clip or behave differently between models. The bounds
  are not a guarantee of correct collision/handling for every car.
- Saving and reloading a profile does not make an unsupported binding valid.

## Build and test

Use Visual Studio 2022 C++ Build Tools, a Windows SDK and CMake 3.24 or newer:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release --output-on-failure --no-tests=error
```

Alternatively, run `Build.cmd`. The output is `build/Release/vi-stance.asi`.
The small required VISE SDK headers are vendored at the pinned upstream revision
listed in [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt); a source checkout
does not download the full VISE repository or any game data.

Optional installation after building:

```powershell
.\Build.ps1 -Install -RunnerDirectory "C:\Games\Larp"
```

The runner must be closed. This copies only our plugin, never the fake menu test
fixture. Local developer paths may be kept in an ignored `build.local.json` file.

## Reporting issues

Include the plugin version, runner and game build, vehicle model, front/rear
settings, reproduction steps and relevant `vise.log` lines. Remove private paths
and personal data before sharing. Do not upload game files or memory dumps.

## License and credits

[MIT](LICENSE). VISE SDK and plate lookup adaptations retain the upstream MIT
notice; see [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).
Thanks to [VISE](https://github.com/letilav0/VISE) for its SDK and menu extension
API, and [VStancer](https://www.gta5-mods.com/scripts/vstancer) for the inspiration.
This project is not affiliated with Rockstar Games, Take-Two or VStancer's author.
