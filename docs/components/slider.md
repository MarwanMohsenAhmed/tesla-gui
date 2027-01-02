[Vitro README](../../README.md) / [Docs](../README.md) / [Components](./index.md) / **Slider**

# Slider (`UiSlider`)

- **Namespace:** `vitro_ui.slider`
- **Builder Factory:** `vitro_ui.builder.slider(label: str) -> UiSlider`
- **Classic Constructors:** `slider_solid(...)`, `slider_glass(...)`, `slider_default(...)`
- **Core Escape Hatch:** `vitro_basic.slider_core.SliderCore` via `.core()` / `.solid.core` / `.glass.core`

`UiSlider` is a continuous or stepped range control featuring an optional floating value bubble, discrete tick marks, unit formatting, keyboard/pointer scrubbing, and distinct Solid vs. Liquid Lens Glass thumb geometry.

## Props Table

### Core & Layout Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `UiSlider.new(label)` | `label: str` | — | Creates a Solid slider (`0.0..100.0`, step `1.0`, value `50.0`, width `220.0`) |
| `.id(id)` | `str` | Same as `label` | Sets unique identifier used in `frame.events` |
| `.label(label)` | `str` | Constructor arg | Updates slider caption |
| `.unit(unit)` | `str` | `""` | Appends unit suffix (e.g., `"%"`, `"dB"`) to value display/bubble |
| `.solid()` / `.glass()` / `.mode(m)` | `SurfaceMode` | `SurfaceMode::Solid` | Switches rendering twin between Solid and Glass |
| `.at(x, y)` | `f32, f32` | `(0.0, 0.0)` | Sets slider origin |
| `.width(w)` | `f32` | `220.0` | Sets track width in pixels |
| `.in_rect(r)` | `LayoutRect` | — | Sets origin `(r.x, r.y)` and width `r.w` |
| `.range(min_val, max_val)` | `f32, f32` | `0.0`, `100.0` | Sets minimum and maximum value bounds |
| `.step_by(s)` | `f32` | `1.0` | Sets value step increment (`0.0` for continuous) |
| `.value(v)` | `f32` | `50.0` | Sets current value |
| `.tint_variant(v)` | `i32` | `0` | Selects semantic filled-track accent variant |
| `.show_bubble(show)` | `bool` | `true` | Shows or hides floating value bubble during interaction |
| `.ticks(count)` | `i32` (`>= 0`) | `0` | Renders `count` evenly spaced tick marks along the track |
| `.track_height(px)` | `f32` (`2.0..24.0` px) | `6.0` (`SLIDER_TRACK_H`) | Sets track bar thickness |
| `.disabled(d)` | `bool` | `false` | Disables scrubbing and dims slider |
| `.font_family(ff)` | `i32` | `0` | Selects label font family index |
| `.label_scale(s)` | `f32` (`0.5..4.0`) | `1.28` | Sets label text scale |
| `.shadow(enabled)` | `bool` | `true` | Enables or disables thumb drop shadow |
| `.reduce_motion(r)` | `bool` | `false` | Reduces thumb stretch/spring animations |
| `.reduce_transparency(r)` | `bool` | `false` | Increases track/thumb opacity |
| `.increase_contrast(c)` | `bool` | `false` | Increases track/border contrast |

### Mode-Specific & Glass Family Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `.tinted_mode(t)` | `bool` | `false` | **Glass only.** Enables Tinted Liquid Glass material |
| `.pointer_shimmer(enabled, strength)` | `bool`, `f32` (`0.0..2.0`) | `false`, `0.0` | **Glass only.** Pointer-driven specular rim shimmer |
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

- `.place_in(r)`, `.set_glass_props(gp)`, `.core() -> SliderCore`
- `.step(mut frame) -> bool` — Returns `true` when value changes and pushes a `ChangeEvent` (`float_val = c.value`, `int_val = c.value.to_i32()`)
- `.render(mut frame)` — Draws active twin using `frame.glass_cfg` and `frame.mcfg`

## Defaults

`UiSlider.new(label)` initializes:

- **Mode:** `SurfaceMode::Solid` (`0`)
- **Geometry:** `(0.0, 0.0)`, `width = 220.0` px, `track_height_px = 6.0` px (`SLIDER_TRACK_H`), vertical hit target `SLIDER_MIN_HIT_H = 44.0` px
- **Range & Value:** `min_val = 0.0`, `max_val = 100.0`, `step = 1.0`, `value = 50.0`, `unit = ""`
- **Visuals:** `tint_variant = 0`, `show_bubble = true`, `tick_count = 0`, `disabled = false`, `shadow_enabled = true`, `label_scale = 1.28`
- **Thumb Geometry:** Solid circular thumb (`10.0 × 10.0` half-extents) vs. Glass capsule Liquid Lens thumb (`13.0 × 9.0` half-extents)

## Glass vs. Solid

- **Solid (`vitro_solid.solid_slider`):** Draws an opaque track, accent fill bar, tick marks, and a `20 × 20` px circular Sequoia knob (`SLIDER_SOLID_THUMB_HALF_W = 10.0`, `SLIDER_SOLID_THUMB_HALF_H = 10.0`) with crisp border and shadow using `push_rect` only.
- **Glass (`vitro_basic_glass.slider`):** Draws a `26 × 18` px capsule Liquid Lens thumb (`SLIDER_GLASS_THUMB_HALF_W = 13.0`, `SLIDER_GLASS_THUMB_HALF_H = 9.0`) that refracts the underlying track and ticks with velocity-sensitive deformation, optional `.pointer_shimmer`, `.tinted_mode`, and full `GlassProps` optical overrides.

## Code Example

```blood
let sld_gain = vitro_ui.builder.slider("Volume")
    .id("sld_volume")
    .unit("%")
    .range(0.0, 100.0)
    .step_by(5.0)
    .value(75.0)
    .ticks(5)
    .track_height(8.0)
    .width(240.0)
    .at(120.0, 320.0)
    .rim(1.45)
    .glass()

// Inside frame loop:
if sld_gain.step(mut frame) {
    let current = sld_gain.core().value
}
sld_gain.render(mut frame)
```

---

← Previous: [Toggle](./toggle.md) &nbsp;|&nbsp; [Component Index](./index.md) &nbsp;|&nbsp; Next: [Stepper](./stepper.md) →
