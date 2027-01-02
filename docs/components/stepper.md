[Vitro README](../../README.md) / [Docs](../README.md) / [Components](./index.md) / **Stepper**

# Stepper (`UiStepper`)

- **Namespace:** `vitro_ui.stepper`
- **Builder Factory:** `vitro_ui.builder.stepper(label: str) -> UiStepper`
- **Classic Constructors:** `stepper_solid(...)`, `stepper_glass(...)`, `stepper_default(...)`
- **Core Escape Hatch:** `vitro_basic.stepper_core.StepperCore` via `.core()` / `.solid.core` / `.glass.core`

`UiStepper` is a compact decrement/increment (`-` / `+`) numeric control supporting press-and-hold autorepeat, optional range wrapping, inline value readout, three size presets, and Solid/Glass twin rendering.

## Props Table

### Core & Layout Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `UiStepper.new(label)` | `label: str` | — | Creates a Solid stepper (`112.0 × 36.0`, `0.0..100.0`, step `1.0`, value `0.0`) |
| `.id(id)` | `str` | Same as `label` | Sets unique identifier used in `frame.events` |
| `.label(label)` | `str` | Constructor arg | Updates stepper label |
| `.solid()` / `.glass()` / `.mode(m)` | `SurfaceMode` | `SurfaceMode::Solid` | Switches rendering twin between Solid and Glass |
| `.at(x, y)` | `f32, f32` | `(0.0, 0.0)` | Sets top-left origin |
| `.width(w)` / `.height(h)` / `.size(w, h)` | `f32` | `112.0 × 36.0` | Sets stepper dimensions |
| `.in_rect(r)` | `LayoutRect` | — | Sets origin and size from `r` |
| `.range(min_val, max_val)` | `f32, f32` | `0.0`, `100.0` | Sets lower and upper numeric bounds |
| `.step_by(s)` | `f32` | `1.0` | Sets increment/decrement step |
| `.value(v)` | `f32` | `0.0` | Sets current numeric value |
| `.size_preset(sz)` | `i32` (`0..2`) | Inferred from height (`1` Regular) | `0` Small, `1` Regular, `2` Large |
| `.show_value(show)` | `bool` | `true` | Shows or hides numeric value readout |
| `.autorepeat(enabled)` | `bool` | `true` | Continuously steps while holding `-` or `+` |
| `.wraps(enabled)` | `bool` | `false` | Wraps from `max_val` to `min_val` (and vice versa) |
| `.repeat_delay(sec)` | `f32` (`0.05..2.0` s) | `0.45` (`STEPPER_REPEAT_DELAY_SEC`) | Initial hold delay before autorepeat begins |
| `.disabled(d)` | `bool` | `false` | Disables stepping and dims control |
| `.font_family(ff)` | `i32` | `0` | Selects font family index |
| `.label_scale(s)` | `f32` (`0.5..4.0`) | `1.0` | Sets label/value text scale |
| `.shadow(enabled)` | `bool` | `true` | Enables or disables drop shadow |
| `.reduce_motion(r)` | `bool` | `false` | Reduces press/hover spring animation |
| `.reduce_transparency(r)` | `bool` | `false` | Increases opacity for accessibility |
| `.increase_contrast(c)` | `bool` | `false` | Strengthens borders and divider contrast |

### Mode-Specific & Glass Family Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `.tinted_mode(t)` | `bool` | `false` | **Glass only.** Enables Tinted Liquid Glass material |
| `.pointer_shimmer(enabled, strength)` | `bool`, `f32` (`0.0..2.0`) | `false`, `0.0` | **Glass only.** Enables pointer-driven specular shimmer |
| `.group(group_id, smooth_min_k)` | `i32`, `f32` (`0.0..64.0`) | `0`, `0.0` | **Glass only.** Joins an SDF smooth-min merge group |
| `.glass_props(gp)` | `GlassProps` | `GlassProps.default()` | Merges a reusable `GlassProps` bundle onto the component without clobbering untouched defaults |
| `.refraction(strength)` | `f32` (`0.0..60.0` px) | `26.0` (untouched) | Overrides Liquid Glass edge refraction strength in pixels |
| `.blur(mix)` | `f32` (`0.0..1.0`) | `0.62` (untouched) | Overrides Kawase backdrop blur mix ratio |
| `.rim(intensity)` | `f32` (`0.0..2.0`) | `1.15` (untouched) | Overrides dual-lobe directional specular rim intensity |
| `.dispersion(spread)` | `f32` (`0.0..12.0` px) | `3.5` (untouched) | Overrides chromatic RGB dispersion spread in pixels |
| `.tint_alpha(alpha)` | `f32` (`0.0..0.6`) | `0.22` (untouched) | Overrides Liquid Glass tint opacity |
| `.tint_rgb(r, g, b)` | `f32, f32, f32` (`0.0..1.0`) | `(0.14, 0.52, 1.00)` (untouched) | Sets custom RGB tint channels |
| `.tint_rgba(r, g, b, a)` | `f32, f32, f32, f32` | — | Shorthand combining `.tint_rgb(r, g, b)` and `.tint_alpha(a)` |
| `.clarity(bias)` | `f32` (`0.0..1.0`) | `0.35` (untouched) | Overrides interior clarity bias |
| `.bevel(px)` | `f32` (`4.0..64.0` px) | `18.0` (untouched) | Overrides SDF bevel rim width in pixels |
| `.glass_preset(preset)` | `i32` (`0..4`) | `0` (`MATERIAL_REGULAR`) | Selects Glass material preset: `0` Regular, `1` Clear, `2` Prominent, `3` Chrome, `4` LiquidLens |

### Runtime & Frame Methods

- `.place_in(r)`, `.set_glass_props(gp)`, `.core() -> StepperCore`
- `.step(mut frame) -> bool` — Returns `true` when value changes and pushes a `ChangeEvent` (`float_val = c.value`, `int_val = c.value.to_i32()`)
- `.render(mut frame)` — Draws active twin

## Defaults

`UiStepper.new(label)` initializes:

- **Mode:** `SurfaceMode::Solid` (`0`)
- **Geometry:** `(0.0, 0.0)`, `112.0 × 36.0` px, `STEPPER_MIN_HIT_PX = 44.0` px
- **Range & Value:** `min_val = 0.0`, `max_val = 100.0`, `step = 1.0`, `value = 0.0`
- **Behavior:** `show_value = true`, `autorepeat = true`, `wraps = false`, `repeat_delay_sec = 0.45`, `disabled = false`, `shadow_enabled = true`, `label_scale = 1.0`

## Glass vs. Solid

- **Solid (`vitro_solid.solid_stepper`):** Renders an opaque segmented pill with 1 px hairline border, top inner highlight, center divider, and crisp opaque hover/press washes on the `-` and `+` halves via `push_rect`.
- **Glass (`vitro_basic_glass.stepper`):** Renders a refractive Liquid Glass capsule via `push_pill` with dual-lobe specular rims, pointer illumination shimmer, tinted mode support, and SDF smooth-min group merging.

## Code Example

```blood
let stp_seats = vitro_ui.builder.stepper("Seats")
    .id("stp_seats")
    .range(1.0, 10.0)
    .step_by(1.0)
    .value(3.0)
    .wraps(true)
    .repeat_delay(0.35)
    .at(120.0, 360.0)
    .glass_props(vitro_ui.builder.glass_frosted())
    .glass()

// Inside frame loop:
if stp_seats.step(mut frame) {
    let seats = stp_seats.core().value.to_i32()
}
stp_seats.render(mut frame)
```

---

← Previous: [Slider](./slider.md) &nbsp;|&nbsp; [Component Index](./index.md) &nbsp;|&nbsp; Next: [TextField](./textfield.md) →
