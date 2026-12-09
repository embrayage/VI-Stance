# Geometry backend and verification scope

## Persistent vehicle lifetime

Menu selection and geometry ownership have separate lifetimes. Exit invalidates
queued menu actions but retains the instance binding and six prepared values.
On-foot ticks maintain retained cars, and re-entry reuses the captured baseline
instead of binding an already-adjusted vehicle again. Reset/Delete are the
explicit ways to restore zero offsets; the plugin no longer restores on exit,
vehicle switching, observation failure, or shutdown.

Maintenance runs at the existing 0.5-second polling cadence, not via a world
scan or a disk write. Identity, 128-bit handle, vehicle/component address, wheel
addresses, suspension ownership and rig-slot pointers are checked before writes.
Despawn/replaced instances are forgotten. Native lowered-suspension mode still
takes priority; temporary binding/override failures are retried without
recapturing an adjusted baseline.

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

## What has and has not been tested

- MSVC Release build with warnings treated as errors.
- Profile schema 3 round trips and strict rejection; nondestructive schema 1/2 migration.
- Real plugin tick/command logic with a simulated host/backend: 0.1-degree
  front/rear commands, bounds, exit/re-entry, repeated transitions, switching,
  unsaved values, reset, override recovery, despawn and handle reuse.
- Matrix math: axle/sign isolation, lengths, orthogonality, zero reset and
  repeated computation without drift. Plugin ABI/menu lifecycle also tested.
- These tests do **not** establish in-game visual correctness, tire contact
  physics, steering interaction or driving stability. Camber is a cached-bind
  orientation adjustment, not a validated physical alignment model. Live checks
  on supported cars are still required.
