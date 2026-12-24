# Gesture Quirks

## Chop-Chop Shake to Toggle Torch

When at least one rootless guest instance is active, `HostHardwareBridge` registers a dedicated
accelerometer listener (`SensorManager.SENSOR_DELAY_UI`) and feeds samples into the pure-Kotlin
`ShakeDetector`.

When no guest instance is active (or when `HostHardwareBridge.stop()` runs), the listener is
unregistered and `ShakeDetector.reset()` is called to avoid unnecessary battery drain.

### Detection Parameters (`ShakeDetector`)

| Parameter | Default | Description |
| --- | --- | --- |
| `thresholdMs2` | `25.0f` (~2.5 g) | Minimum dynamic linear acceleration above gravity for a peak. |
| `windowMs` | `350L` | Maximum elapsed time from the first peak to the final reversal. |
| `requiredReversals` | `2` | Minimum number of strong direction reversals (~120°+ apart) in a window. |
| `cooldownMs` | `1_200L` | Minimum time after a trigger before another shake can fire. |
| `gravityAlpha` | `0.9f` | Low-pass smoothing factor for estimating gravity during calm periods. |
| `reversalCosThreshold` | `-0.5f` | Maximum dot-product cosine between peaks to count as a reversal. |

A slow tilt adapts the gravity estimate without exceeding `thresholdMs2`, and normal walk/step
noise stays well below `thresholdMs2`.

### Action & Guest Event

On detection, `HostHardwareBridge`:

1. Verifies the bridge is running and at least one rootless instance is active (under `tickLock`).
2. Toggles the host flashlight via `handleTorchRequest("on" | "off")` — the same code path used by
   `torch.req` — which updates `torchOn` and persists ownership via `BridgeStateStore`.
3. Atomically writes `run/gesture.json` in each active instance directory:

```json
{"event":"shake_torch","on":true,"ts":1700000000000}
```

Existing torch ownership rules remain in effect: stopping the bridge or closing the last active
instance releases the torch so it is never left on after the guest stops.
