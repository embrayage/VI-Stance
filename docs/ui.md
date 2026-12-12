# Dedicated UI and official dependencies

VI-Stance v0.6 does not modify or distribute VISE core, VISE Menu or VISE Luau.
Its window is rendered by the official `vise.ui.on_hud`, `window`, `text`,
`same_line` and `button` APIs. F6 and keyboard/gamepad navigation use official
`vise.input` polling. The standard VISE overlay and Luau watcher must be enabled.
The original trainer menu can remain installed unchanged.

## Backend bridge

The C++ backend installs its own generated `scripts/vi_stance.luau` at startup
from `plugins/vi-stance/ui/vi_stance.luau`. Only two fixed bootstrap placeholders
are replaced: its own snapshot address and a random backend-session nonce.
No arbitrary native calls, executable code or file paths are accepted from UI requests.
The bootstrap uses the standard runner layout; custom script directories are not
currently inferred from VISE configuration.

Status is a fixed 256-byte backend-owned snapshot read with the official checked
`vise.memory.read` API. A revision counter surrounds writes. The UI accepts only
matching even revisions, magic/version and session, avoiding mixed-frame values.
Snapshot protocol **2** retains the original six i32 values at offsets 20–40 and
adds front diameter, front wheel width, rear diameter and rear wheel width at
224, 228, 232 and 236 respectively. Feedback ends at byte 223; total size remains
256 bytes. The plugin and UI template must be updated together.
Local development also uses the reserved tail at 240/244/248/252 for diagnostic call,
output, scaled and invalid counters. These do not expose vehicle pointers.
The window title identifies the local development version for user-run tests.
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
Mouse interactions depend on official overlay capture state and are not claimed
as live-validated; keyboard/gamepad navigation is the primary path.

### Gameplay input lock (0.6.1)

The UI reports open/close independently of car selection and sends a 250 ms
heartbeat only while open. C++ holds a 1,250 ms monotonic-clock lease; the import
filters themselves check expiry, so gameplay recovers even if script ticks stop.
A UI draw handler that stops rendering is closed after 750 ms of script time.
Normal close and script unload send an explicit release. These transient control
messages are not vehicle edits or profile saves.

Following VISE's host-IAT approach, our plugin swaps only the runner executable's
import slots in memory: GetAsyncKeyState, optional GetKeyboardState/GetKeyState,
GetRawInputData, XInputGetState and optional DispatchMessageW/A. It never writes
the runner executable or VISE binaries. Official Luau/VISE modules retain their
own raw imports, keeping menu navigation alive. Only F6 key messages are reserved;
other window messages continue to the existing VISE/ImGui/window chain.

Relative raw mouse movement/buttons/wheel and gameplay XInput buttons, sticks
and triggers are neutralized. Absolute raw-mouse coordinates are not warped.
XInput return/error codes stay intact, and packet tags change on lock/release so
the runner does not reuse cached held controls. Enter/Escape/F6 and pad A/B held
through close are drained until released. This covers the selected Larp runner's
native keyboard/raw-mouse/XInput paths; alternate runners or direct non-XInput
HID paths are not claimed as live-validated.

Import swaps are conditional on ownership. If another menu hooks a slot later,
unload leaves that slot intact and keeps referenced hook code mapped to avoid a
dangling callback. No global VISE XInput suppression mask is overwritten.
Tests cover actual protected import slots on a synthetic PE image, neutral state,
error forwarding, lease expiry without ticks, restoration, held exit keys/buttons,
F6 reservation and coexistence with earlier/later menu hooks. The selected runner's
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
