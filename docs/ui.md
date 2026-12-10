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
Vehicle state is copied to the UI on script ticks; render callbacks use cached
values and enqueue named actions only. No raw vehicle pointers are exposed to UI.

UI actions are persisted on script ticks using official `vise.storage` to the
UI's own sandboxed `.data/vi_stance.json`. Writes occur only for queued actions
or acknowledgements, never per rendered frame. The backend polls for changes
at most every 50 ms, compares bounded contents (not file timestamps), validates
the JSON schema, session, monotonically
ordered request IDs and vehicle-selection epoch, then executes commands on its
script tick. Unknown commands are ignored; old-session/acknowledged IDs cannot
replay. A car change invalidates previously rendered actions rather than applying
them to the new car. These transient requests are not vehicle-profile saves.

The UI handles 32 pending requests; files are capped at 16 KiB. Vehicle profiles
retain their separate strict/atomic schema 1/2/3 storage. Backend shutdown marks
the snapshot offline; unreadable/stale snapshot memory disables UI actions.

## Input and verification

F6 opens/closes the panel. Up/Down selects rows/actions, Left/Right adjusts,
Enter/A resets the selected field or runs an action, Escape/B closes and Ctrl+S
saves. Delete needs confirmation. Keys do not change runner MNK configuration.
Mouse interactions depend on official overlay capture state and are not claimed
as live-validated; keyboard/gamepad navigation is the primary path.

The integration fixture loads the **official unmodified v0.3.2 Luau binary**,
binds a headless implementation of its public UI ABI, watches the real generated
script and runs the actual backend tick/command logic with simulated vehicles.
It covers six rows, a 0.1-degree command, independent RESET, feedback/acknowledgement,
cross-car rejection, Save and offline state. It does not start the game or hook
graphics. A separate developer preview rendered the actual script through ImGui;
real in-game scaling, input and mission sequences still need confirmation.
