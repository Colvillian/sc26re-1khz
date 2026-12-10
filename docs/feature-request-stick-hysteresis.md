# Feature Request: Stick Moving Deadzone (Hysteresis) & Velocity Smoothing / Slew-Rate Limiter

Hi! First, thank you for all the incredible work on `sc26re-1khz`—the 1 kHz polling and onboard remapper have been awesome.

I wanted to request two optional per-stick filtering parameters for the onboard remapper to help with precision steering and rider lean in racing/motocross sims (like *Motocross The Game*, *MX Bikes*, etc.), where players currently have to chain external Windows drivers (ViGEmBus / vJoy / Joystick Gremlin) to get smooth mid-throw control:

### 1. Stick Hysteresis / Moving Deadzone (e.g., `0% – 10%`)
* **What it does:** Anchors a small dead-band around the stick's *current* held position rather than just center (`0%`), ignoring tiny thumb micro-jitters when holding a steady lean angle (e.g., holding `75%` left in a rut without `1–3%` thumb wobble bleeding through).
* **Reference logic (similar to Joystick Gremlin's `deadzone_filter.py`):**

```c
// On each 1 kHz tick (for 16-bit signed axis -32768..32767):
// threshold = (hysteresis_pct / 100.0f) * 32767
if (abs(current_axis - last_sent_axis) > threshold) {
    last_sent_axis = current_axis;
}
// Output last_sent_axis
```

### 2. Stick Velocity Smoothing / Slew-Rate Limiter ("Direct Lean" style damping)
* **What it does:** Limits how fast the output axis can change per millisecond (or applies a configurable exponential moving average / low-pass filter) so rapid thumb flicks smoothly ramp into full lean rather than snapping violently.
* **Reference logic:**
  * **Slew-rate cap:** Clamp `delta = target_axis - current_output` to `[-max_step_per_ms, +max_step_per_ms]` each 1 kHz tick.
  * **Or EMA Low-Pass:** `filtered_axis += alpha * (raw_axis - filtered_axis)` with a configurable smoothing factor.

Having either (or both) built directly into the 1 kHz firmware loop per profile would completely eliminate the need for third-party virtual controller drivers on PC while keeping zero added driver latency. Thanks for considering this!
