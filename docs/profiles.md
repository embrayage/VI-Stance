# Profile format

The filename combines a 16-digit lowercase model identifier, `__`, and the
hex-encoded bytes of the normalized plate. For example, the **fictional** model
`0123456789abcdef` and plate `ABC123` produce:

```text
0123456789abcdef__414243313233.ini
```

Schema 2 stores four independent offsets, in millimetres:

```ini
schema=2
model=0123456789abcdef
plate_hex=414243313233
front_height_mm=-20
rear_height_mm=10
front_track_width_mm=40
rear_track_width_mm=20
```

- Negative height lowers the chosen axle relative to the captured baseline.
- Positive track width widens the chosen axle by that **total** amount.
- Each value must be an integer in `[-100, 100]`.
- The embedded model and plate must match the requested vehicle's identity.
- Plates allow at most eight ASCII letters, digits or spaces before trimming.
  Case and outer padding are normalized; internal spaces remain significant.

Unknown, missing, duplicate, mixed-schema, truncated and out-of-range fields are
rejected. A failed load does not silently substitute default values. Saves use
a complete temporary file followed by atomic replacement, preserving an old
profile if replacement fails.

## Legacy migration

Schema 1 uses `height_mm` and `track_width_mm`. These values load symmetrically
onto both axles. Reading does not change the file; the next explicit Save writes
schema 2. Keep a backup before manually editing profiles.
