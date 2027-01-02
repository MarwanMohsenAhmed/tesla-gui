[Vitro README](../../README.md) / [Docs](../README.md) / [Components](./index.md) / **Toggle**

# Toggle (`UiToggle`)

- **Namespace:** `vitro_ui.toggle`
- **Builder Factory:** `vitro_ui.builder.toggle(label: str) -> UiToggle`
- **Classic Constructors:** `toggle_solid(...)`, `toggle_glass(...)`, `toggle_default(...)`
- **Core Escape Hatch:** `vitro_basic.toggle_core.ToggleCore` via `.core()` / `.solid.core` / `.glass.core`

`UiToggle` is a binary on/off switch with spring-driven thumb physics, optional I/O accessibility labels, semantic tint variants, accessibility flags, and a Liquid Lens glass thumb in Glass mode.

## Props Table

### Core & Layout Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `UiToggle.new(label)` | `label: str` | — | Creates a Solid toggle with `id = label`, `label = label`, initial state `false` |
| `.id(id)` | `str` | Same as `label` | Sets unique identifier used in `frame.events` |
| `.label(label)` | `str` | Constructor arg | Sets adjacent text label |
| `.solid()` / `.glass()` / `.mode(m)` | `SurfaceMode` | `SurfaceMode::Solid` | Switches rendering twin between Solid and Glass |
| `.at(x, y)` | `f32, f32` | `(0.0, 0.0)` | Sets toggle track origin |
| `.in_rect(r)` | `LayoutRect` | — | Positions toggle at `(r.x, r.y)` |
| `.on(initial_on)` | `bool` | `false` | Sets initial boolean on/off value |
| `.tint(v)` / `.tint_variant(v)` | `i32` | `0` | Selects semantic active track tint variant |
| `.size_preset(sz)` | `i32` (`0..2`) | `1` (`TOGGLE_SIZE_REGULAR`) | `0` Small, `1` Regular, `2` Large |
| `.show_on_off_labels(show)` | `bool` | `true` | Displays accessibility I/O indicators inside the track |
| `.disabled(d)` | `bool` | `false` | Disables interaction and dims switch |
| `.font_family(ff)` | `i32` | `0` | Selects label font family index |
| `.label_scale(s)` | `f32` (`0.5..4.0`) | `1.30` | Sets label text scale |
| `.shadow(enabled)` | `bool` | `true` | Enables or disables thumb/track shadow |
| `.reduce_motion(r)` | `bool` | `false` | Reduces spring overshoot/stretch animation |
| `.reduce_transparency(r)` | `bool` | `false` | Increases track/thumb opacity for legibility |
| `.increase_contrast(c)` | `bool` | `false` | Strengthens borders and active contrast |

### Mode-Specific & Glass Family Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `.tinted_mode(t)` | `bool` | `false` | **Glass only.** Enables iOS 26.1+ / macOS Tahoe Tinted Liquid Glass look |
| `.pointer_shimmer(enabled, strength)` | `bool`, `f32` (`0.0..2.0`) | `false`, `0.0` | **Glass only.** Enables pointer-driven specular illumination shimmer |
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

- `.set_mode(next_mode)`, `.set_at(x, y)`, `.place_in(r)`, `.set_on(v)`, `.set_glass_props(gp)`
- `.is_on() -> bool`, `.core() -> ToggleCore`, `.sync_from_active_core()`
- `.step(mut frame) -> bool` — Syncs mode & appearance env, updates switch state, pushes `ChangeEvent` on toggle
- `.on_change(mut frame, handler: (bool) -> ())` — Calls `handler(u.is_on())` when toggled
- `.render(mut frame, label_x: f32)` — Draws toggle and its label aligned at `label_x`

## Defaults

`UiToggle.new(label)` initializes:

- **Mode:** `SurfaceMode::Solid` (`0`)
- **Geometry:** `(0.0, 0.0)`, `size_preset = TOGGLE_SIZE_REGULAR` (`1`), `TOGGLE_MIN_HIT_PX = 44.0` px
- **State:** `value = false` (off), `tint_variant = 0`, `disabled = false`, `show_on_off_labels = true`, `shadow_enabled = true`, `label_scale = 1.30`
- **Thumb Aspect Ratio:** `TOGGLE_SOLID_THUMB_ASPECT = 1.00` (circular thumb in Solid) vs. `TOGGLE_GLASS_THUMB_ASPECT = 1.24` (elongated Liquid Lens capsule thumb in Glass)

## Glass vs. Solid

- **Solid (`vitro_solid.solid_toggle`):** Renders an opaque Sequoia pill track with a perfectly circular `1.00` aspect thumb via `push_rect`, crisp hairline border, and contact shadow. `.tint_rgb(...)` also propagates into `core.use_custom_tint` for custom active track colors in Solid mode.
- **Glass (`vitro_basic_glass.toggle`):** Renders an elongated `1.24` aspect Liquid Lens thumb (`MATERIAL_LIQUID_LENS`) that refracts the track underneath during hover/drag/toggle, with optional `.tinted_mode`, `.pointer_shimmer`, `.glass_preset`, and SDF group merging.

## Code Example

```blood
let tog_auto = vitro_ui.builder.toggle("Auto-save")
    .id("tog_auto")
    .on(true)
    .show_on_off_labels(true)
    .at(320.0, 260.0)
    .tinted_mode(true)
    .pointer_shimmer(true, 1.2)
    .glass()

// Inside frame loop:
tog_auto.on_change(mut frame) |enabled| {
    // react to new boolean state `enabled`
}
tog_auto.render(mut frame, 120.0)
```

---

← Previous: [Button](./button.md) &nbsp;|&nbsp; [Component Index](./index.md) &nbsp;|&nbsp; Next: [Slider](./slider.md) →
