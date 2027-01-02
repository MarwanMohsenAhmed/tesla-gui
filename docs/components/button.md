[Vitro README](../../README.md) / [Docs](../README.md) / [Components](./index.md) / **Button**

# Button (`UiButton`)

- **Namespace:** `vitro_ui.button`
- **Builder Factory:** `vitro_ui.builder.button(label: str) -> UiButton`
- **Classic Constructors:** `button_solid(...)`, `button_glass(...)`, `button_default(...)`
- **Core Escape Hatch:** `vitro_basic.button_core.ButtonCore` via `.core()` / `.solid.core` / `.glass.core`

`UiButton` is an interactive push button supporting text, icon, and icon-only content modes, four semantic variants (default, borderless, prominent, destructive), three size presets, loading/disabled states, optional dragging, and smooth-min Liquid Glass group merging.

## Props Table

### Core & Layout Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `UiButton.new(label)` | `label: str` | — | Creates a Solid button with `id = label` and `label = label` |
| `.id(id)` | `str` | Same as `label` | Sets unique identifier used in `frame.events` and `SceneRegistry` |
| `.label(label)` | `str` | Constructor arg | Updates the displayed button label |
| `.solid()` / `.glass()` / `.mode(m)` | `SurfaceMode` | `SurfaceMode::Solid` | Switches rendering twin between Solid and Glass |
| `.at(cx, cy)` | `f32, f32` | `(0.0, 0.0)` | Sets button center position and synchronizes position springs |
| `.width(w)` | `f32` | `120.0` | Sets button width in pixels (clamped to `min_width`) |
| `.in_rect(r)` | `LayoutRect` | — | Sets width to `r.w` and centers button at `(r.x + r.w * 0.5, r.y + r.h * 0.5)` |
| `.variant(v)` | `i32` (`0..3`) | `0` (`SOLID_BTN_DEFAULT`) | `0` Default, `1` Borderless, `2` Prominent, `3` Destructive |
| `.prominent()` / `.destructive()` / `.borderless()` | — | — | Convenience shorthands for `.variant(2)`, `.variant(3)`, `.variant(1)` |
| `.size_preset(sz)` | `i32` (`0..2`) | `2` (Large, `44.0` px) | `0` Small (`28.0` px), `1` Regular (`36.0` px), `2` Large (`44.0` px) |
| `.small()` / `.regular()` / `.large()` | — | — | Convenience shorthands for `.size_preset(0 / 1 / 2)` |
| `.icon(icon_kind)` | `i32` | `0` | Sets vector icon identifier from `vitro_basic.icons` |
| `.content_mode(cm)` | `i32` (`0..2`) | `1` | `0` Icon + Text, `1` Text only, `2` Icon only |
| `.radius(r)` | `f32` (`0.0..64.0` px) | Effective pill radius | Overrides corner radius on both Solid and Glass twins |
| `.disabled(d)` | `bool` | `false` | Disables pointer/keyboard interaction and dims appearance |
| `.loading(l)` | `bool` | `false` | Shows loading state and suppresses clicks |
| `.draggable(d)` | `bool` | `false` | Enables spring-driven pointer dragging |
| `.font_family(ff)` | `i32` | `0` | Selects font family index |

### Mode-Specific & Glass Family Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `.solid_fill(r, g, b)` | `f32, f32, f32` (`0.0..1.0`) | Theme token | **Solid only.** Overrides opaque fill RGB |
| `.solid_accent(r, g, b)` | `f32, f32, f32` (`0.0..1.0`) | System Accent | **Solid only.** Overrides accent RGB |
| `.solid_border(r, g, b)` | `f32, f32, f32` (`0.0..1.0`) | Theme hairline | **Solid only.** Overrides 1 px border RGB |
| `.group(group_id, smooth_min_k)` | `i32`, `f32` (`0.0..64.0`) | `0`, `0.0` | **Glass only.** Joins an SDF smooth-min merge group (`in_group = group_id > 0`) |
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

- `.set_mode(next_mode)`, `.set_at(cx, cy)`, `.set_width(w)`, `.place_in(r)`, `.set_glass_props(gp)`
- `.is_glass() -> bool`, `.is_solid() -> bool`, `.core() -> ButtonCore`, `.sync_from_active_core()`
- `.step(mut frame) -> bool` — Returns `true` on click and records a `ClickEvent` in `frame.events`
- `.on_click(mut frame, handler: () -> ())` — Executes `handler()` when `.step(mut frame)` returns `true`
- `.render(mut frame)` — Draws active twin using `frame.glass_env()` / `frame.solid_env()`

## Defaults

`UiButton.new(label)` initializes:

- **Mode:** `SurfaceMode::Solid` (`0`)
- **Geometry:** Center `(0.0, 0.0)`, width `120.0` px, height `44.0` px (`size = 2`, Large), minimum hit target `MIN_HIT_TARGET_PX = 44.0` px
- **Appearance:** `variant = 0` (`SOLID_BTN_DEFAULT`), `content_mode = 1` (text), `icon_kind = 0`, `font_family = 0`
- **State:** `disabled = false`, `loading = false`, `draggable = false`
- **Glass:** `GlassProps.default()` (`has_overrides() == false`), `group_id = 0`, `smooth_min_k = 0.0`, `in_group = false`

## Glass vs. Solid

- **Solid (`vitro_solid.solid_button`):** Renders an opaque Sequoia/iOS 18 rounded rect via `push_rect` with 1 px hairline border, top inner highlight, hover/press wash overlays, and two-layer contact + elevation shadow. Supports `.solid_fill`, `.solid_accent`, and `.solid_border` custom RGB overrides. Zero Glass GPU cost (`pill_count == 0`).
- **Glass (`vitro_basic_glass.button`):** Renders a Liquid Glass pill via `push_pill` with Kawase backdrop blur, SDF edge refraction, dual-lobe directional specular rim, pointer-driven illumination shimmer, and optional SDF smooth-min group merging (`.group(id, k)` with `merge_spring`). Resolves per-button `GlassProps` against `frame.glass_cfg` at draw time.

## Code Example

```blood
let btn_save = vitro_ui.builder.button("Save")
    .id("btn_save")
    .prominent()
    .width(120.0)
    .at(640.0, 380.0)
    .solid()

let btn_launch = vitro_ui.builder.button("Launch")
    .id("btn_launch")
    .prominent()
    .radius(20.0)
    .width(136.0)
    .at(790.0, 380.0)
    .group(7, 14.0)
    .glass_props(vitro_ui.builder.glass_crystal().tint_rgba(0.14, 0.52, 1.0, 0.34))
    .glass()

// Inside frame loop:
btn_save.on_click(mut frame) {
    // handle save click
}
if btn_launch.step(mut frame) {
    // handle launch click
}
btn_save.render(mut frame)
btn_launch.render(mut frame)
```

---

[Component Index](./index.md) &nbsp;|&nbsp; Next: [Toggle](./toggle.md) →
