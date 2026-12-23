# Dedicated UI and official dependencies

## Shop access

The **Shop access** switch in F6 → Options starts OFF. When enabled it checks the player's driven vehicle
independently of stance, plate changes, profile availability and wheel count.
It clears PVBlocked independently on the vehicle and its mod kit, and the
no-respray flag when present. It leaves installed parts and trackers alone.
The original flags are restored on exit, switching drivers, OFF or unloading
if the same vehicle and component identities can still be verified.

The status reports the flags, not a successful registration. Wait for
**PV cleared: vehicle + kit** on the Patriot, close F6, then drive to the door.
If you were already at a closed door, leave the trigger area and return.
If the door stays shut, try **Patriot SUV tags** on the same approach.
This second test only appears on a detected '92 Patriot with the expected
military tags in both records. It temporarily substitutes the SUV tags from
a civilian vehicle without replacing the model, plate or parts. It resets
on exit and is not required for the first test.
Register through the game and test a Mod Shop. Keep the switch enabled
when taking delivery of a previously blocked vehicle. It does not create
shop inventory or bypass progression, payment, tracker or other game rules.
If the door stays shut, note the F6 status and the game's message; search
the VISE log for `VI-Stance shop access:`.

## Drift mode (F6, cars only)

The Drift mode switch in Options applies the Vectre's Drift steering lock
(1.31 radians, about 75.1 degrees), traction bias (0.5245), low-speed loss
multiplier (0), road peak/sliding grip (1.15/1.30) and off-road peak/sliding
grip (1.05/1.23). It does not install a shop kit or change suspension, engine,
gearing, or saved presets.

While enabled, Front peak grip and Rear peak grip independently adjust the
road peak coefficient from 0.50 to 2.50 in 0.05 steps. Use the minus/plus
buttons or Left/Right. RESET or Enter/A returns only that axle to 1.15.
Sliding and off-road coefficients stay at their Drift defaults.

The override is temporary. Toggle it off or switch cars to restore the prior
settings. If the stock suspension calibration left the Drift lock behind
while the loss multiplier returned to stock, OFF uses the model's original
lock. The button refuses shared or unrecognized handling data.

**Alpha limitation:** activation and restoration require recognizable road
traction references on all four wheels. If F6 reports unavailable wheel
data or cannot restore steering, move fully onto paved road and retry
before switching vehicles. This was observed on a Riata with mixed wheel
contacts.

## Optional phone and F6 ownership (v0.8.3-alpha.1)

F6 and the optional phone retain one shared command queue. The phone receives
the panel visibility callback and closes its tuning view while F6 is open, so
one input cannot trigger edits in both UIs. Its tick and unload callbacks are
fault-isolated: an app error disables only the app and logs a message, while F6
navigation and the gameplay input lease keep running. Missing or broken phone
modules remain optional. The test host can exercise `broken-phone` without any
phone dependencies; a `phone <official UI-kit dir>` fixture also loads the real app.

## F6 rendering

The header shows the selected vehicle name, not a plate number. The name is
for display only; switching vehicles still invalidates pending edits.

VI-Stance does not modify or distribute VISE core, VISE Menu or VISE Luau.
Apex prefers the native sprite atlas when VISE exposes its game UI and natives.
The panel runs on the script tick even if VISE 0.9.1 skips the DX12 overlay
in frame generation safe mode. The same layout supports overlay primitives
via `vise.ui.on_hud` when the atlas is unavailable. If overlay callbacks
stop for 180 ms, the script can also switch to the game HUD.
One renderer owns input per opening. The next opening checks again.
If drawing fails, the panel releases the input lease. The game path requires
VISE picture loading and native calls, but not the phone or the UI kit.

Keep the three `scripts/lib/vi_stance_*` files together. Do not confuse
them with the optional phone files whose names begin with `vise_stance_`.
The native path logs `VI-Stance F6: game HUD active` in the VISE log.
No change to `frame_gen_compat` is needed.

The atlas packs static labels as individual sprites to stay within the
game's shared sprite budget. Dynamic values use smaller runs. To rebuild
the checked-in font assets from the repository root on Windows, compile
`tools/HudAtlas.cs` with the .NET Framework C# compiler and System.Drawing,
then run the resulting tool from that root. The game does not need .NET.
Run `python tools/test_f6_hud.py <path-to-luau-cli>` to test the no-overlay
path, including click alignment, Ctrl, tabs, slider dragging and input release.

The panel owns its pointer, layout and hitboxes: official VISE
does not forward ImGui mouse-button events to a HUD while its main overlay is
hidden. No shared ImGui context/bridge is replaced. A native-widget fallback is
retained for hosts without the pointer backend. F6 and keyboard/gamepad navigation use official
`vise.input` polling. The standard VISE overlay and Luau watcher must be enabled.
The original trainer menu can remain installed unchanged.

## Apex controls

The Stance tab displays one axle at a time. Move to the tabs or axle selector
with Up/Down, then use Left/Right to switch. A curved arrow resets just its row.
The footer actions reload or save the vehicle profile, not a preset slot.
The Presets tab has separate Apply, Save, Bind and Clear controls per slot.
Airfit and Static are under Suspension. Options contains Drift, Shop access,
Reset all and Delete profile. Motorbikes omit unsupported adjustments.

Dragging sends `set_<row>_<tick>` with a zero-based row (front then rear)
and a discrete position. The backend checks the limits and step before
applying it through the same selection and bike guards as a button edit.
A drag is cancelled on Ctrl, loss of focus, vehicle change or resize.

## Backend bridge

The C++ backend installs its own generated `scripts/vi_stance.luau` at startup
from `plugins/vi-stance/ui/vi_stance.luau`. Only two fixed bootstrap placeholders
are replaced: its own snapshot address and a random backend-session nonce.
No arbitrary native calls, executable code or file paths are accepted from UI requests.
The bootstrap uses the standard runner layout; custom script directories are not
currently inferred from VISE configuration.

Status is a fixed 512-byte backend-owned snapshot read with the official checked
`vise.memory.read` API. A revision counter surrounds writes. The UI accepts only
matching even revisions, magic/version and session, avoiding mixed-frame values.
Snapshot protocol **4** retains the original six i32 values at offsets 20–40 and
adds front diameter, front wheel width, rear diameter and rear wheel width at
224, 228, 232 and 236 respectively. Feedback ends at byte 223; total size remains
512 bytes. The plugin and UI template must be updated together.
The reserved tail at 240/244/248/252 stores diagnostic call,
output, scaled and invalid counters. These do not expose vehicle pointers.
The window title identifies the release version.
Offset 444 reports the wheel count (2 for a bike, 4 for a car, 0 when
unselected). F6 and the optional phone suppress track and camber on bikes.
Offset 440 contains the Static slot (0 = Airfit, 1–3 = rigid preset). Static
suppresses the automatic flag without deleting the user's Airfit preference.
The extension at 256 stores Airfit flags, order, duration, automatic slot
choices, preset availability/selection, key-capture status, progress and speed.
Three six-value presets occupy 296–367; global key/modifier bindings occupy
368–391. Pointer state occupies 392–431: flags (full guard/foreground/Ctrl/left/desktop cursor/relative motion),
client coordinates and size, press/release serials, press origin and cumulative
wheel units. Coordinates use the same client-pixel space as official HUD drawing.
Offsets 432/436 store the Parked slot (0=Off, 1..3=preset) and actual automatic
state (0=Unknown, 1=Stopped, 2=Moving, 3=Parked). Total size stays 512 bytes.
Plugin and UI must be updated together.
No vehicle pointer is exposed. Airfit vehicle actions carry the same
selection generation as existing commands; global key configuration is session-bound.
Vehicle state is copied to the UI on script ticks; render callbacks use cached
values and enqueue named actions only. No raw vehicle pointers are exposed to UI.

UI actions are persisted on script ticks using official `vise.storage` to the
UI's own sandboxed `.data/vi_stance.json`. Writes occur only for queued actions
or acknowledgements, never per rendered frame. The backend polls for changes
at most every 20 ms, compares bounded contents (not file timestamps), validates
the JSON schema, session, monotonically
ordered request IDs and vehicle-selection epoch, then executes commands on its
script tick. Unknown commands are ignored; old-session/acknowledged IDs cannot
replay. A car change invalidates previously rendered actions rather than applying
them to the new car. These transient requests are not vehicle-profile saves.

The UI handles 32 pending requests; files are capped at 16 KiB. Vehicle profiles
retain their separate strict/atomic schema 1/2/3/4 storage. Backend shutdown marks
the snapshot offline; unreadable/stale snapshot memory disables UI actions.

## Input and verification

F6 opens/closes the panel. Up/Down selects rows/actions, Left/Right adjusts,
Enter/A resets the selected field or runs an action, Escape/B closes and Ctrl+S
saves. Delete needs confirmation. Keys do not change runner MNK configuration.
The mouse operates panel buttons by default. Hold Ctrl for camera motion, release
Ctrl to return to the UI. The 354 x 580 panel matches the preview in client pixels and only shrinks to fit short or narrow windows. Software cursor and hitboxes do not depend on the trainer being visible.
Clicks require a press and release on the same visible button; Ctrl, focus changes
and panel entry cancel pending clicks.

### Gameplay input lock (0.6.1)

The UI reports open/close independently of car selection and sends a 250 ms
heartbeat only while open. C++ holds a 1,250 ms monotonic-clock lease; the import
filters themselves check expiry, so gameplay recovers even if script ticks stop.
A UI draw handler that stops rendering is closed after 750 ms of script time.
Normal close and script unload send an explicit release. These transient control
messages are not vehicle edits or profile saves.

Following VISE's host-IAT approach, our plugin swaps only the runner executable's
import slots in memory: GetAsyncKeyState, optional GetKeyboardState/GetKeyState,
GetRawInputData, XInputGetState, optional DispatchMessageW/A and SetCursorPos. It never writes
the runner executable or VISE binaries. Official Luau/VISE modules retain their
own raw imports, keeping menu navigation alive. F6 key messages are reserved. While leased, button/wheel messages are consumed
before reaching runner action latches; motion and raw-input cleanup messages
continue to the existing window chain.

The release also chains the actual foreground game window procedure (same process
only). Host DispatchMessage import filtering was insufficient: the real dev.2
runner log still showed an F6 capture toggle to `unlocked=true`. Reserving F6 at
the receiving window prevents that native camera release regardless of the
message pump/provider. Ordinary motion and raw-input messages are forwarded.
The procedure is restored on shutdown if we still own it; a later overlay hook
is preserved, our forwarding callback remains mapped and becomes inactive.
No synthetic key is sent to the game and no persisted runner bind is edited.

Keyboard and raw mouse coverage are enough to reserve F6 and clicks at
the game window; a missing XInput import does not disable that protection.
A visible desktop cursor takes precedence over the software pointer when free.
If the runner confines it to the centre pixel, the HUD integrates relative
motion in client coordinates for drawing, pressing and dragging. The desktop
clip and cursor visibility counters are never changed. The log reports
`pointer=relative`, `pointer=desktop` or `pointer=HUD`.

Raw motion is neutral while pointing in the panel.
SetCursorPos requests from the host are ignored during that cursor lease so
virtual-stick runners cannot continually recenter the pointer. While Ctrl is
held in the foreground, raw motion and right-stick axes pass through, while
movement/trigger/button state stays neutral. Releasing Ctrl restores UI mode.
The host may still confine the cursor to its window; no global mouse setting is
changed. UI imports remain unfiltered. Ctrl does not propagate as a game action.
The lease fails open on expiry/close/unload. Enter/Escape/F6, mouse left/right
and pad A/B held through close are drained until released. This covers the
selected runner's raw mouse/XInput paths; unrelated direct HID paths are not
claimed as live-validated.

Import swaps are conditional on ownership. If another menu hooks a slot later,
unload leaves that slot intact and keeps referenced hook code mapped to avoid a
dangling callback. No global VISE XInput suppression mask is overwritten.
Tests cover actual protected import slots on a synthetic PE image, neutral state,
error forwarding, lease expiry without ticks, restoration, held exit keys/buttons,
F6 reservation through both imports and a real offline message-only window,
and coexistence with earlier/later import and window hooks. The selected runner's
required imports have also been checked offline, without starting the game.

The integration fixture loads the **official unmodified v0.3.2 Luau binary**,
binds a headless implementation of its public UI ABI, watches the real generated
script and runs the actual backend tick/command logic with simulated vehicles.
It covers ten rows, 0.1-degree/1% commands, independent RESET (100% for dimensions),
feedback/acknowledgement, cross-car rejection, Save/Reload and offline state.
The same integration check also passes with the official v0.4.0 Luau binary.
It does not start the game or hook
graphics. A separate developer preview rendered the actual script through ImGui;
real in-game scaling, input and mission sequences still need confirmation.
