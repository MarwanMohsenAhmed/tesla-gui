[Vitro README](../../README.md) / [Docs](../README.md) / [Components](./index.md) / **Segmented**

# Segmented Control (`UiSegmented`)

- **Namespace:** `vitro_ui.segmented`
- **Builder Factory:** `vitro_ui.builder.segmented(items: Vec<SegmentItem>) -> UiSegmented`
- **Classic Constructors:** `segmented_solid(...)`, `segmented_glass(...)`, `segmented_default(...)`
- **Item Type:** `vitro_basic.segmented_core.SegmentItem { id: str, label: str, icon_kind: i32, disabled: bool }`
- **Core Escape Hatch:** `vitro_basic.segmented_core.SegmentedCore` via `.core()` / `.solid.core` / `.glass.core`

`UiSegmented` is a horizontal multi-option selector with spring-gliding selection indicator, pointer drag-scrubbing across segments with overdrag rubber-banding, per-segment disabled state, optional dividers, and Solid/Glass twin rendering.

## Props Table

### Core & Layout Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `UiSegmented.new(items)` | `Vec<SegmentItem>` | — | Creates a Solid segmented control (`id = "segmented"`, `240.0 × 34.0`, `selected_index = 0`) |
| `.id(id)` | `str` | `"segmented"` | Sets unique identifier used in `frame.events` |
| `.solid()` / `.glass()` / `.mode(m)` | `SurfaceMode` | `SurfaceMode::Solid` | Switches rendering twin between Solid and Glass |
| `.at(x, y)` | `f32, f32` | `(0.0, 0.0)` | Sets top-left origin |
| `.width(w)` / `.height(h)` / `.size(w, h)` | `f32` | `240.0 × 34.0` | Sets control dimensions (min height `28.0` px, min segment width `44.0` px) |
| `.in_rect(r)` | `LayoutRect` | — | Sets origin and size from `r` |
| `.selected(idx)` | `i32` | `0` (first enabled) | Sets active segment index |
| `.tint_variant(v)` | `i32` (`0..3`) | `0` | Selects semantic accent tint variant |
| `.size_preset(sz)` | `i32` (`0..2`) | Inferred (`1` Regular) | `0` Small (`28.0` px), `1` Regular (`34.0` px), `2` Large (`40.0` px) |
| `.disabled(d)` | `bool` | `false` | Disables entire control |
| `.dividers(show)` | `bool` | `true` | Shows or hides vertical hairline dividers between inactive segments |
| `.inner_pad(px)` | `f32` (`0.0..24.0` px) | `3.0` (`SEGMENTED_INNER_PAD_PX`) | Inset padding between outer track and active indicator |
| `.text_dir(dir)` | `i32` | `0` | Text/layout direction (`0` LTR, `1` RTL) |
| `.font_family(ff)` | `i32` | `0` | Selects segment label font family index |
| `.label_scale(s)` | `f32` (`0.5..4.0`) | `1.14` (Regular) | Sets label scale (`1.06` Small, `1.14` Regular, `1.22` Large) |
| `.reduce_motion(r)` | `bool` | `false` | Reduces gliding spring overshoot |
| `.reduce_transparency(r)` | `bool` | `false` | Increases track/thumb opacity |
| `.increase_contrast(c)` | `bool` | `false` | Strengthens track borders and active contrast |

### Mode-Specific & Glass Family Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `.shadow(enabled)` | `bool` | `true` | **Solid only.** Toggles two-layer Sequoia ambient + contact shadow on the selected pill |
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

- `.set_glass_props(gp)`, `.core() -> SegmentedCore`
- `.step(mut frame) -> bool` — Returns `true` when selection changes and pushes a `ChangeEvent` (`int_val = c.selected_index`, `float_val = c.selected_index.to_f32()`)
- `.render(mut frame)` — Draws active twin

## Defaults

`UiSegmented.new(items)` initializes:

- **Mode:** `SurfaceMode::Solid` (`0`)
- **Geometry:** `(0.0, 0.0)`, `240.0 × 34.0` px (`SEGMENTED_HEIGHT_REGULAR`), `inner_pad_px = 3.0`, `min_seg_width_px = 44.0`, `min_hit_target_px = 44.0`
- **State:** `id = "segmented"`, `selected_index = 0` (automatically skips disabled initial items), `tint_variant = 0`, `show_dividers = true`, `disabled = false`
- **Drag Constants:** `SEGMENTED_DRAG_THRESHOLD_PX = 5.0`, `SEGMENTED_MAX_OVERDRAG_SLOTS = 0.14`

## Glass vs. Solid

- **Solid (`vitro_solid.solid_segmented`):** Renders an opaque Sequoia recessed track and elevated opaque active pill with subtle top highlight and two-layer shadow via `push_rect`.
- **Glass (`vitro_basic_glass.segmented`):** Renders a Liquid Glass recessed track with a gliding Liquid Lens refractive selection capsule via `push_pill`, adaptive backdrop contrast (`GlassAppearanceEnv`), and optional SDF group merging.

## Code Example

```blood
let items: Vec<vitro_basic.segmented_core.SegmentItem> = [
    vitro_basic.segmented_core.SegmentItem { id: "day", label: "Day", icon_kind: 0, disabled: false },
    vitro_basic.segmented_core.SegmentItem { id: "week", label: "Week", icon_kind: 0, disabled: false },
    vitro_basic.segmented_core.SegmentItem { id: "month", label: "Month", icon_kind: 0, disabled: false },
]

let seg_range = vitro_ui.builder.segmented(items)
    .id("seg_range")
    .size(270.0, 36.0)
    .at(120.0, 200.0)
    .selected(1)
    .dividers(false)
    .inner_pad(4.0)
    .refraction(34.0)
    .glass()

// Inside frame loop:
if seg_range.step(mut frame) {
    let idx = seg_range.core().selected_index
}
seg_range.render(mut frame)
```

---

← Previous: [SearchField](./searchfield.md) &nbsp;|&nbsp; [Component Index](./index.md) &nbsp;|&nbsp; Next: [TabBar](./tabbar.md) →
