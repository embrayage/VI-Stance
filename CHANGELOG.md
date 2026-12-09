# Changelog

## v0.4.0-alpha.1 — persistent stance and independent camber

- Keep each tuned live vehicle's settings after exit or switching vehicles,
  including unsaved edits; reuse its original baseline on re-entry.
- Maintain tracked cars on foot and discard despawned/replaced instances without
  stale-pointer writes. Recognized native resets are reapplied.
- Add front/rear camber in **0.1-degree steps**, bounded to -15 through +15 degrees.
- Save all six offsets using schema 3; schema 1/2 load with zero camber and are
  never rewritten merely by reading.
- Reset/Delete clear all six offsets. Height/track retain their existing units.
- Five passing offline suites, including simulated tick/lifetime regression tests.
- Camber uses guarded per-instance cached-bind transforms. No shared handling edits.
  New live camber/parked-vehicle checks are pending; this remains experimental.

## v0.3.1-alpha.1 — first public prerelease

- Independent front/rear ride height and total track width.
- Model + normalized license plate profiles, schema 2.
- Read-only compatibility with legacy symmetric schema 1 profiles.
- English interface, tooltips and documentation.
- Original-value restore and guarded per-instance bindings for game build 1.0.2.1.
- Four passing offline test suites.

The earlier symmetric prototype was tested on one SUV. The independent-axle
version's menu loaded in-game, but live asymmetric adjustment and broader driving
compatibility remain unverified. This release intentionally remains experimental.
