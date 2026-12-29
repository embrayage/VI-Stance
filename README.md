# VI-Stance

## v0.8.9-alpha.1 — Native stutter fix and classic support

**[Download the Windows x64 ZIP](https://github.com/embrayage/VI-Stance/releases/download/v0.8.9-alpha.1/VI-Stance-v0.8.9-alpha.1-windows-x64.zip)**

One plugin supports classic **1.0.2.1** and the native layouts verified with
**Tequila 0.8.2** and **LMB Moonshot 0.9.0**. Native detection runs once at
startup, fixing the repeated memory searches that caused hitches every half second.
See [how detection works](docs/geometry.md#classic-and-native-detection-1021).

### Apex F6 panel

Press **F6** to open the panel in the top-right corner. It measures 354 x 580 px
and shrinks only when needed to fit the window.

- **Stance**: select Front axle or Rear axle. Drag a slider, use the minus/plus buttons for precise steps or click the curved arrow to reset just one value.
- **Presets**: save, apply or bind any of the three slots.
- **Suspension**: choose Airfit or Static. Set automatic states, order and duration in Airfit.
- **Options**: Drift and axle grip, Shop access, Reset all and Delete profile.

![Apex F6 panel, rear axle (offline HUD preview)](docs/apex.png)

Reload and Save profile are always available. The panel supports Frame Generation.
No modified VISE files or changes to frame generation settings are needed.
Extract both folders from the ZIP for the panel and optional phone app.
For F6 only, keep `plugins/` and the three `scripts/lib/vi_stance_*` files.
See [phone setup](#phone-app-optional) for the optional phone files.

### Shop access

Use **F6 → Options → Shop access** while driving, before approaching a Pay 'n' Spray.
Leave it on while using the game's own registration and Mod Shop menus.
The experimental switch follows the driver's current vehicle until disabled
or the game is restarted. It does not mark a vehicle as owned, create missing
mod kits, change the vehicle model or write into a story save. See
[Shop access](docs/ui.md#shop-access) for limitations.

## v0.8.6-alpha.1 — Drift mode and independent axle grip

Open **F6** in a supported four-wheel car and toggle **Drift mode** under
**Options**. This temporary setting uses steering and traction
values measured on a Drift-equipped Vectre. Adjust **Front peak grip**
and **Rear peak grip** independently (0.50 to 2.50, step 0.05). RESET
returns just that axle to 1.15. Drift is separate from Airfit, Static,
saved profiles and the phone controls.

**Known limitation:** if a wheel is using off-road traction data, Drift
can report that wheel data is unavailable. Try again with all four wheels
on paved road. See [Drift mode](docs/ui.md#drift-mode-f6-cars-only).

## v0.8.5-alpha.1 — Motorbike suspension, Airfit and Static

For two-wheel vehicles, F6 and the phone now offer independent front and
rear ride height, diameter and tire width. Airfit presets recall the two
heights, not the wheel dimensions. Use Both wheels, Front first or Rear first,
automatic Moving / Stopped / Parked and the existing global key bindings.
Static limits front and rear travel independently. Track and camber are
car-only. This is an alpha: suspension behavior may vary by bike and terrain.

## v0.8.4-alpha.1 — Static suspension and parked cars

Saved cars can now wait for the player to reach the parking level instead of
losing their physics wake 30 seconds after discovery. Each car checks its own
collision readiness and suspension response. The two-car apartment scenario
passed in simulation but has not yet been reproduced in game with this fix.

F6 shows axle and wheel adjustments, then all three presets and bindings,
then the Airfit / Static selector. Static keeps the current stance and
changes suspension behavior only. You can still edit, save and recall presets
using the panel, shortcuts or phone. Switch back to Airfit for automatic
transitions. The physical travel limit is experimental and may vary by vehicle.
See [Airfit and Static](docs/airfit.md) for mode selection and storage.

## v0.8.3-alpha.1 — first appearance, Airfit and phone app

- Saved four-wheel cars can receive their stance **before you get in**, including
  personal cars at startup and Scooter Bros deliveries. Discovery checks streamed
  vehicles within 100 m and requires an exact model and plate match. It does not
  change your F6 or phone selection.
- A parked car gets a second physics wake if needed. If all four wheels still
  show a frozen suspension history, a one-time downward wake at 0.05 m/s is
  attempted without changing horizontal velocity. See [geometry](docs/geometry.md).
- Airfit waits **0.5 seconds** after engine shutdown or restart before animating.
  Manual presets and discovery of an already parked vehicle do not incur that delay.
  Front first and Rear first now keep both axles active through the full transition.
- F6 takes priority over phone input and remains usable if the phone module fails.
  Existing profiles, presets and key bindings are preserved.

## v0.8.2-alpha.1 — Optional phone app, nearby tuning and motorbike wheels

- Keep the car just left selected on foot while it is your last vehicle and within **30 m**.
- Add **Stance**, an optional in-game phone app. The **F6 panel remains available** whether or not the app is installed.
- Add independent front/rear **wheel diameter and tire width** for motorbikes.
- Motorbikes without plate data use `BIKE` per model; cars retain their real model+plate identity.
- Preserve existing profiles, presets and binds. GTA VI save synchronization and sound effects are not included.

Thanks to [bagelshootingvertigo](https://github.com/bagelshootingvertigo) for
[#2](https://github.com/embrayage/VI-Stance/pull/2),
[#4](https://github.com/embrayage/VI-Stance/pull/4) and
[#5](https://github.com/embrayage/VI-Stance/pull/5).

## v0.8.1-alpha.1 — Parked / engine-off preset

Airfit automatic mode gains **Parked: Off / Preset 1 / 2 / 3**. A configured
Parked preset takes priority while the engine is off, including on tracked cars
after exit. Restarting restores the stopped/moving preset through the existing
smooth transition. Parked defaults to Off for existing settings. Enable
**Automatic stop / moving / parked** to use the configured slot.

GTA VI save synchronization is **not included**; profiles and presets retain
their existing local storage. Plugin and UI template must be updated together.
See [Airfit settings](docs/airfit.md) for engine-state and persistence details.

## v0.8.0-alpha.1 — Airfit presets and mouse UI

**Airfit** adds three per-vehicle presets for front/rear ride height, camber and
track width. Save a stance to Preset 1/2/3, then apply it from the UI or with
your own configurable keyboard bindings. Wheel diameter and wheel thickness
remain separate, non-preset settings.

- Smooth transitions with **All four**, **Front first** or **Rear first**.
- Configurable total transition time (0.25–10 s, default 2 s).
- Optional automatic stopped/moving presets, with hysteresis and a stop delay.
- Native stopped/moving suspension height is compensated instead of stacking
  another height animation on top of Airfit.
- F6 opens a clickable, tabbed panel. Hold **Ctrl** for camera movement;
  release Ctrl to resume UI interaction. Gameplay actions remain locked.
- Official VISE and runner files stay unchanged. No sound effect is included.

Airfit and pointer clicks were tested in game by the maintainer. The latest F6
window-chain correction for Ctrl camera has passed offline regression tests;
its in-game confirmation is still pending. This remains an **alpha release**.

See [Airfit behavior and storage](docs/airfit.md), [changelog](CHANGELOG.md) and
[UI/input details](docs/ui.md). Existing profiles, presets and binds are retained.

## Features

- Five settings per axle on cars, three on bikes, each with a slider, reset and **- / +** and its current value:
  height, camber, track, wheel diameter and wheel width, independently for each axle.
- Height and total track width: **5 mm steps**, -200 to +200 mm.
- Camber: **0.1-degree steps**, -15.0 to +15.0 degrees.
- Wheel diameter (entire rim + tire): **75–120%**, maximum **+20%**.
- Wheel width (thickness): **75–150%**. Both use **1% steps**; RESET is **100%**.
- Per-setting RESET affects only that value. Save/reload/reset-all/delete actions.
- While the panel is open, runner gameplay keyboard, mouse buttons/wheel and
  XInput actions are neutralized. The mouse operates the UI by default; hold Ctrl
  for camera motion. Navigation reads unfiltered input.
- Live vehicle tracking after exit, guarded reference recovery, active-protagonist
  handling, retry of initial profile/binding failures and last-player-car discovery.
- Schema 4 saves all ten settings. Existing schema 1/2/3 profiles remain compatible,
  with wheel diameter/width at 100%; reads never rewrite files.

Track width is the **total axle change**: +20 mm moves each wheel outward by
10 mm. Negative camber leans tire tops inward; positive leans them outward.
Wheel width changes thickness, not axle spacing. Native wheel radii and widths
are adjusted together with the visual mesh. Larger contact radii can raise the
car physically; ride height remains a separate suspension setting.
All adjustments are relative to the captured baseline, not absolute measurements.

## Requirements

- Windows x64 and the supported game build **1.0.2.1**.
- Official [VISE v0.3.2](https://github.com/letilav0/VISE/releases/tag/v0.3.2)
  or a compatible version, with the **official Luau plugin** installed.
- Official overlay and script watching enabled in the runner's `vise.ini`:

```ini
[vise]
enable_overlay = true
enable_luau_watch = true
```

Keep your other existing settings. No VISE component needs source modification.
The current bootstrap uses the standard `plugins/` and `scripts/` runner layout.

## Install / migrate from v0.5

1. Close the game.
2. If you installed v0.5's modified menu, **restore the official VISE Menu**
   from VISE's own release or your original backup. Keep its personal settings.
3. Install VISE's official Luau plugin and enable the settings above.
4. Extract both folders from `VI-Stance-v0.8.9-alpha.1-windows-x64.zip` into the runner executable
   directory, normally `Larp/bin/`. On Tequila 0.8.2, install into the root for classic
   mode and into `native/` for native mode. Update both copies if you use both modes.
5. Launch normally and press **F6** to open VI-Stance.

```text
Larp/bin/
  larp.exe
  vise_core.dll                 # official VISE, unchanged
  vise.ini
  plugins/
    vise-menu.asi               # optional official menu, unchanged
    vise-luau.asi               # official VISE Luau, unchanged
    vi-stance.asi
    vi-stance/
      ui/vi_stance.luau         # our UI template
      profiles/                # your existing profiles, not distributed
  scripts/
    vi_stance.luau              # generated by our backend at startup
    lib/
      vi_stance_hud.luau        # F6 rendering without the DX12 overlay
      vi_stance_font.luau
      vi_stance_font.png
    .data/vi_stance.json        # transient acknowledged UI commands
```

The backend generates its own UI script from the installed template at startup.
Other mods/scripts are not replaced. Do not copy development test executables
or old fake/modified menu binaries into your installation.

**F6 and frame generation:** leave VISE's frame generation compatibility mode
on its default. The native panel needs the three HUD files above, not the phone
app. It also works when VISE skips the DX12 overlay. See [F6 rendering](docs/ui.md#f6-rendering).

## Controls

- **F6**: open/close the dedicated VI-Stance window; **Escape / gamepad B** closes.
- **Up/Down / D-pad**: move between the tabs row, axle selector, settings and actions.
- **Left/Right / D-pad**: change tab or axle, or adjust the selected setting (hold to repeat).
- **Enter / gamepad A**: RESET the selected setting, or run the selected profile action.
- **Ctrl+S**: save the current vehicle's profile.
- **Mouse**: click buttons or drag sliders; **hold Ctrl**: camera.
- **Presets → Save**: save an Airfit slot. **Apply** or a configured bind recalls it.
- Profile deletion requires a second confirmation.

Keyboard/gamepad navigation is independent of the VISE trainer menu. Mouse
clicks use the panel's own HUD hitboxes, without opening the trainer. Hold Ctrl
for camera motion; release it to return to the panel. The game input lock does not modify
MNK bindings or VISE components. F6 is reserved at the actual game window as
well as the host import boundary, preventing the runner's capture shortcut
from toggling alongside our panel. Closing the
panel releases the lock, with Enter/Escape and A/B held through close drained
until released. A short lease fails open if the UI stops sending heartbeats;
missing render callbacks also close the panel and release gameplay.

Select **Save profile** to keep the vehicle's settings across sessions. A row RESET or
**Reset all** changes runtime offsets only; the saved file remains unchanged.
**Reload profile** discards prepared changes for the saved version. **Delete profile**
removes that car's saved settings, zeroes height/track/camber and restores dimensions to 100%.

## Phone app (optional)

The Windows ZIP already includes the app and pictures under `scripts/lib/`.
The phone requires **official VISE 0.5.0+**, the official Luau plugin and
the official VISE UI kit (`ui_kit_draw.luau`,
`ui_kit_font.luau`, `ui_kit_atlas.png`) in `scripts/lib/`.

Phone controls: **arrows**, **Enter**, **Backspace/Escape**, or a gamepad.
The phone app does not support mouse clicks. Use one tuning interface at a time.
To disable the app, close the game and rename only `scripts/lib/vise_stance_app.luau`
to `vise_stance_app.luau.disabled`; F6 keeps working. Restore its name to re-enable it.


[`phone-app/`](phone-app/README.md) holds Stance, an app on the in-game phone (VISE 0.5.0) in addition to the
F6 panel: an air-suspension controller with the car drawn live, presets, Airfit, sequence and profiles.
When its files are in `scripts/lib/`, `ui/vi_stance.luau` starts it beside the panel, in the same script, and
it sends its commands through the panel's queue; F6 keeps working, and without the app nothing changes.
Nothing in the plugin changes for it. The car and rim pictures it can show are made from the game's models and are not in this
repository (`phone-app/tools/carpics/` makes them).

## Persistence and limits

Exiting a car keeps its live settings, including unsaved edits. Within 30 m on foot the car you left
stays selected, so its settings can still be changed. Re-entry reuses
recognized original baselines. Rebuilt wheel/suspension references are recovered
only after validation, without stacking recognized offsets. Read/binding failures
are retried, including on foot. Saved cars can be rediscovered through the last-player-vehicle
or nearby-vehicle query without re-entry; there is no world-wide vehicle scan.

- Four-wheel cars with recognized bindings. Motorbikes (two wheels): height,
  wheel diameter, tire width, Airfit and Static; no track or camber controls.
- A different model or plate remains a different profile. Only motorbikes without
  plate data share one profile per model (stored under the plate `BIKE`).
- Native lowered suspension and unrecognized live overrides retain priority.
- Extreme offsets can clip. Camber is not a validated physical alignment model.
- Despawned cars are not kept alive; an unexposed recreated car still needs discovery.

See [profile format](docs/profiles.md), [geometry scope](docs/geometry.md) and
[UI transport](docs/ui.md).

## Build and verification

Use Visual Studio 2022 C++ Build Tools, a Windows SDK and CMake 3.24+:

```powershell
.\Build.cmd
```

Eleven CPU suites cover nearby discovery, profile parsing, selection, persistence/recovery, geometry
and baseline math, plugin ABI without VISE Menu, the UI wire protocol and real
import-slot input filtering/restoration/coexistence on a synthetic PE fixture.
The actual shipped UI also passes a headless integration check against the
**unmodified official Luau binary** and real backend command/tick logic with
simulated cars and bikes: adaptive rows, 0.1-degree/1% changes, independent RESET, acknowledgements,
stale-car rejection, Save/Reload, open/close input leases, render-loss recovery and offline state.
The UI also passes against the official v0.4.0 and v0.5.0 Luau binaries. A standalone rendered preview has
been inspected. Exact in-game mission transitions, input capture, display scaling
and driving stability still need live confirmation.

Fetch the official test runtime (not distributed) and the pinned phone assets for the ZIP (Python 3.10+):

```powershell
python tools/fetch_official_vise.py
./build/Release/ui_runtime_tests.exe ./build/official-vise/plugins/vise-luau.asi ./ui/vi_stance.luau
python tools/fetch_phone_assets.py
python tools/package_release.py
```

The helper verifies the official archive checksum and extracts dependencies
without patches. Optional local installation copies VI-Stance, its template and F6 HUD files:

```powershell
.\Build.ps1 -Install -RunnerDirectory "C:\Games\Larp"
```

The game must be closed and the official Luau plugin must already be installed.

## License

[MIT](LICENSE). VISE SDK adaptations retain the upstream MIT notice; see
[THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt). This project is not affiliated
with Rockstar Games, Take-Two or VStancer's author.
