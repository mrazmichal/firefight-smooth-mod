# Prediction telemetry
- Sample the last successfully rendered forecast for tick N once, when authoritative tick N+1 arrives. Do not count each render as a new independent forecast.
- Compare ship and camera endpoint positions in 16.16 world units, using Euclidean distance; compare shortest wrapped heading error in degrees. Also compute screen-relative ship endpoint error (ship minus camera). Retain signed x/y errors.
- Compare a constant-velocity baseline B at the same target tick using N-1 and N confirmed snapshots; this isolates forecast accuracy from rendering latency. Do not compare interpolation A against future truth as though it were a forecast.
- Record the fraction alpha and time remaining when the last forecast was drawn. Measure the endpoint correction, not the actual frame-to-frame jump, which also contains normal motion.
- Include transition/collision outliers, but flag discontinuities above the existing camera jump threshold; discard unmatched ship/tick, pause/menu/demo/network samples. Record discarded count.
- Emit CSV-compatible per-tick telemetry with mission and tick identifiers, plus periodic count, mean, RMS, p50, p95, p99 and maximum for each metric. Browser panel uses these records, permits CSV download and keeps sessions local. B is a shadow baseline, not a separate gameplay run.
- Verify Release browser build and existing CI; live gameplay statistics are required to validate accuracy. No change to authoritative game state or physics.
