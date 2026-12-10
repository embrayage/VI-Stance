# VI-Stance

**Persistent front/rear ride height, track width and camber for GTA VI, powered by VISE.**

VI-Stance is a Windows x64 C++ plugin for [VISE](https://github.com/letilav0/VISE).
It adjusts four-wheel vehicles, keeps their settings after exit, and saves by
**model + license plate**. Inspired by VStancer's tuning workflow; this is a
separate implementation, not a GTA V plugin port.

## Experimental release

The current prerelease is **v0.5.0-alpha.1**. The plugin reports `0.5.0-lab` internally.

- Seven plugin suites plus two companion-menu suites and a real-binary ABI smoke
  check cover profiles, lifetime/recovery, baseline math, row navigation and lifecycle.
- A standalone rendered menu preview has been inspected. This is not an in-game test.
- The earlier symmetric prototype was tested in-game on one SUV, including
  height/width changes, restoring original values, saving and reloading.
- The earlier independent-axle version loaded its menu in-game, but a full live
  asymmetric-vehicle test is **not yet complete**. The last attempt was stopped
  by a VISE vehicle-spawning/native fault. This is not a claim of broad vehicle
  compatibility or a long driving stability test.
- The new camber backend is based on static inspection of the exact-build
  per-wheel cached bind transforms. Camber visuals, steering interaction and
  parked-vehicle persistence still need in-game validation; offline host tests
  simulate the geometry backend, not the game. See [geometry notes](docs/geometry.md).

## Features

- Independent **front ride height** and **rear ride height**.
- Independent **front track width** and **rear track width**.
- Independent **front camber** and **rear camber**, in **0.1-degree steps**,
  bounded to **-15.0 through +15.0 degrees**.
- Height/width retain 5 mm steps, bounded to -100 through +100 mm.
- Adjustments remain on each tuned live vehicle after exit or switching cars,
  including unsaved edits; no baseline recapture on re-entry.
- Profiles keyed by the model's 64-bit identifier and normalized license plate.
- Automatic profile loading on first entry into a vehicle instance.
- Guarded recovery when a mission or character transition rebuilds internal wheel
  or suspension storage, preserving recognized baselines rather than stacking offsets.
- Discovery of the game's last-player vehicle on foot when it has a matching saved
  profile. This is not a world-wide vehicle scan.
- Six compact rows with **RESET | - | +**, current values, and per-setting reset.
- Save, reload, reset all six adjustments, and delete profile actions.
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

No game files, runner executable, VISE core runtime, NVIDIA files, caches, personal
profiles, or game memory captures are distributed here.

## Install

1. Install VISE and VISE Menu from their official release.
2. Close the game.
3. Back up your existing `plugins/vise-menu.asi`.
4. Download `VI-Stance-v0.5.0-alpha.1-windows-x64.zip` from this repository's
   [Releases](https://github.com/embrayage/VI-Stance/releases).
5. Extract it into the **runner executable's directory**. On a normal Larp
   installation, that is `Larp/bin/`, where `larp.exe` is located.

The resulting layout should include:

```text
Larp/bin/
  larp.exe
  xinput1_4.dll          # installed by VISE
  vise_core.dll         # installed by VISE
  plugins/
    vise-menu.asi       # inline-control companion supplied in the full bundle
    vi-stance.asi
```

Do **not** put the plugin in the raw game/archive directory. Do not copy the
development test fixtures named `vise-menu.asi` from the plugin build folder.
The full release includes a **real VISE Menu companion**, built from pinned MIT
VISE v0.3.2 sources with an optional inline-control extension. It replaces only
the menu plugin, not VISE core, its configuration, the runner or your profiles.
Its source builder and dependency checksums are included here. With stock VISE
Menu, VI-Stance falls back to grouped RESET/minus/plus actions on separate rows.

VI-Stance does not change keyboard/mouse bindings. If the runner already supplies
MNK input, VISE's separate MNK plugin is not required by VI-Stance.

## Use

1. Enter an existing four-wheel car.
2. Press **F4** or **Insert**.
3. Open **Extensions & Custom Menus → VI-Stance - prototype**.
4. Select a height, camber or width row. **Left/Right** decrease/increase;
   **Enter / gamepad A** performs **RESET** for that row only. This follows VISE's
   keyboard/gamepad navigation; it does not add mouse capture.
5. Select **Save this vehicle's profile** to keep all six values across sessions.

The order is front height, front camber, front width, rear height, rear camber,
rear width. Each row shows its current value beside RESET, minus and plus.
Rows are inactive when no supported vehicle is selected. Resetting one row
does not touch the other five values or overwrite its saved profile.

Negative camber leans the tire tops inward; positive camber leans them outward.
Camber is an offset from the authored wheel bind, not an absolute alignment measurement.

**Reset all six adjustments** restores zero offsets without deleting the saved
profile. **Delete profile** removes that car's saved settings and resets it.
Leaving the vehicle or entering another one no longer restores vanilla values.
Each tracked live instance keeps its settings, including unsaved edits. Re-entry
resumes those edits; use **Reload profile** to discard them for the saved version.
Despawned/replaced instances are forgotten without writes to stale pointers.
For a newly spawned instance, its saved profile loads when you first enter it
or when the game exposes it as the last-player vehicle. Profile read errors
and initially unavailable geometry are retried, including after exit.
This plugin does not scan all NPC cars or prevent game despawning.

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
- No wheel-size adjustment or global/shared handling edits.
- Entered cars and a saved last-player vehicle are tracked; other recreated cars
  still need to be discovered by the game/current-vehicle path.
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

Build the real inline-control companion separately (Python 3, CMake on PATH):

```powershell
python tools/build_menu_support.py
./build/Release/menu_integration_tests.exe ./build/menu-support/menu/Release/vise-menu.asi ./build/Release/vi-stance.asi
python tools/package_release.py --with-menu-support
```

This downloads checksum-pinned MIT VISE sources and ImGui, not game data. The
companion output is `build/menu-support/menu/Release/vise-menu.asi`. Its two
tests run automatically; `inline_preview.exe --out preview.png` renders a
standalone sample. Never install a fake-menu fixture in place of this output.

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
