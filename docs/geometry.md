# Geometry backend and verification scope

## Persistent vehicle lifetime

Menu selection and geometry ownership have separate lifetimes. Exit invalidates
queued menu actions but retains the instance binding and ten prepared values.
On-foot ticks maintain retained cars, and re-entry reuses the captured baseline
instead of binding an already-adjusted vehicle again. Reset/Delete are the
explicit ways to restore zero offsets and 100% dimensions; the plugin no longer restores on exit,
vehicle switching, observation failure, or shutdown.

Maintenance runs at the existing 0.5-second polling cadence, not via a world
scan or a disk write. Identity, 128-bit handle, vehicle/component address, wheel
addresses, suspension ownership and rig-slot pointers are checked before writes.
Despawn/replaced instances are forgotten. Native lowered-suspension mode still
takes priority; temporary binding/override failures are retried without
recapturing an adjusted baseline.

### Transition recovery (0.5)

Logical identity is handle + vehicle address + model + plate, independent of
wheel/component replacement. A failed apply attempts a fresh guarded binding.
Recognizable applied/original height, basis and track state are reconciled
against the previous baseline before reapplying; offsets are not added on top
of themselves. New verified replacement storage can carry new authored baselines.
Unknown height/orientation overrides in unchanged storage remain refused.

The active player ped is resolved directly. Player-switch transitions defer
writes and invalidate queued UI actions without discarding desired settings.
The last-player-vehicle native can discover a recreated saved car while on foot;
unrelated world vehicles are not enumerated. Profile read failures and initially
unavailable bindings keep their state and retry. Recovery logs identify the plate.

Since v0.6 the modified menu companion is removed. A dedicated Luau UI uses
official VISE APIs and a VI-Stance-owned transport. Commands retain the selection
epoch from the rendered vehicle; all geometry operations remain on script ticks.
A row RESET affects one field only. See [UI transport](ui.md).

## Camber

The supported executable is the Xbox Series `1.0.2.1` layout with PE timestamp
`0x6af783d4`, image size `0x0b06d000`, and entry-byte guards. Local static
inspection used an executable with SHA-256
`e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993`.
The new observations came from ordinary PE/Capstone inspection, not REA Evidence
or live execution; the connected REA deep provider was not configured.

The cached slot-0 bind matrix is read by the rig updater at RVA `0x05125b00`
and the transform/animation path at `0x04f527c0`. The existing backend already
uses the translation of this same per-wheel cache for total track width.
The new backend rotates its three basis vectors about vehicle-local Y with
mirrored left/right signs, retaining authored lengths, matrix padding and
translation. It always computes from the captured original basis, not from
last frame's adjusted basis. The per-instance refresh flag used by the engine's
cached-rig updater is marked after basis/track changes.

Height remains a guarded per-wheel suspension-runtime setting. Neither camber
nor track width modifies shared model/handling data. Current bases must match
our last applied basis or the original baseline before modification; unrelated
rotation overrides are refused. Recognized native resets can be reapplied.

## Visual wheel dimensions (0.7)

Diameter scales the local Y/Z basis vectors equally, so the complete rim+tire
assembly stays circular as it spins. Wheel width scales the local X basis
vector (axle direction), not the wheel center/track. Each axle has independent
integer scales from 75 to 150 percent in 1% steps; 100 is the authored baseline.
Scaling precedes camber rotation, preserving the existing camber angle, matrix
padding and translation. Targets are always computed from the original basis;
repeated ticks do not accumulate scale. Recovery reconciles the complete
scaled/rotated basis, including a recognized native reset.

Only the existing guarded per-instance rig cache is written. No new game offsets,
shared wheel models or handling fields are introduced. Dimensions are visual:
collision radius/width, tire contact physics and handling remain unchanged.
Ride height does not automatically compensate for diameter changes.
Targets and current bases must pass finite-value and basis-length guards before
writes; unknown overrides remain refused. The existing exact-build guards apply.

REA opened the supported artifact during this investigation, but deep analysis
was unavailable because no supported decompiler provider was configured. No new
REA decompilation or live physics validation is claimed for wheel dimensions.

## What has and has not been tested

- MSVC Release build with warnings treated as errors.
- Profile schema 4 round trips and strict rejection; nondestructive schema 1/2/3 migration.
- Real plugin tick/command logic with a simulated host/backend: 0.1-degree
  front/rear commands, 1% diameter/width commands, bounds, exit/re-entry, repeated transitions, switching,
  unsaved values, reset, override recovery, despawn and handle reuse.
- Matrix math: axle/sign isolation, lengths, orthogonality, zero reset and
  repeated computation without drift, independent diameter/thickness scales and
  composite scale/camber recovery. Plugin ABI without a menu dependency and
  dedicated UI transport/runtime integration are also tested.
- These tests do **not** establish in-game visual correctness, tire contact
  physics, steering interaction or driving stability. Camber is a cached-bind
  orientation adjustment, not a validated physical alignment model. Live checks
  on supported cars are still required.
