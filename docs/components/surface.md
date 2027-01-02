[Vitro README](../../README.md) / [Docs](../README.md) / [Components](./index.md) / **Surface**

# Surface (`UiSurface`)

- **Namespace:** `vitro_ui.surface`
- **Builder Factory:** `vitro_ui.builder.surface(title: str) -> UiSurface`
- **Classic Constructors:** `surface_solid(...)`, `surface_glass(...)`, `surface_default(...)`
- **Core Escape Hatch:** `vitro_basic.surface_core.SurfaceCore` via `.core()` / `.solid.core` / `.glass.core`

`UiSurface` is a card/panel container with optional title, subtitle, padding presets, geometric shapes (rounded rect, capsule, circle), interactive hover/press/focus springs, loading/disabled states, and full Glass/Solid twin parity.

## Props Table

### Core & Layout Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `UiSurface.new(title)` | `title: str` | — | Creates a Solid surface with `id = title`, `title = title`, `subtitle = ""` |
| `.id(id)` | `str` | Same as `title` | Sets unique identifier |
| `.title(title)` | `str` | Constructor arg | Sets header title string |
| `.subtitle(subtitle)` | `str` | `""` | Sets secondary subtitle string |
| `.solid()` / `.glass()` / `.mode(m)` | `SurfaceMode` | `SurfaceMode::Solid` | Switches rendering twin between Solid and Glass |
| `.at(x, y)` | `f32, f32` | `(0.0, 0.0)` | Sets top-left origin |
| `.width(w)` / `.height(h)` / `.size(w, h)` | `f32` | `320.0 × 220.0` | Sets surface dimensions (minimum `MIN_SURFACE_DIM_PX = 44.0` px) |
| `.in_rect(r)` | `LayoutRect` | — | Sets origin and size from `r` |
| `.radius(r)` | `f32` | `18.0` | Sets corner radius in pixels |
| `.elevated()` | — | Default in Solid | Solid `SOLID_SURFACE_ELEVATED` (`3`) / Glass `SURFACE_REGULAR` (`0`) |
| `.regular()` | — | — | Solid `SOLID_SURFACE_PRIMARY` (`0`) / Glass `SURFACE_REGULAR` (`0`) |
| `.prominent()` | — | — | Solid `SOLID_SURFACE_PROMINENT` (`2`) / Glass `SURFACE_PROMINENT` (`2`) |
| `.clear()` | — | — | Solid `SOLID_SURFACE_PLAIN` (`4`) / Glass `SURFACE_CLEAR` (`1`) |
| `.interactive(b)` | `bool` | `false` | Enables hover, press, focus, and click interaction |
| `.padding_preset(p)` | `i32` (`0..2`) | `1` (`PAD_REGULAR`) | `0` `PAD_COMPACT`, `1` `PAD_REGULAR`, `2` `PAD_SPACIOUS` |
| `.shape(shape_kind)` | `i32` (`0..2`) | `0` (`SHAPE_ROUNDED_RECT`) | `0` Rounded Rect, `1` Capsule, `2` Circle |
| `.disabled(d)` | `bool` | `false` | Disables interaction and dims surface |
| `.loading(l)` | `bool` | `false` | Activates loading state |
| `.font_family(ff)` | `i32` | `0` | Selects header font family index |

### Mode-Specific & Glass Family Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `.solid_fill(r, g, b)` | `f32, f32, f32` (`0.0..1.0`) | Theme token | **Solid only.** Overrides opaque surface fill RGB |
| `.solid_accent(r, g, b)` | `f32, f32, f32` (`0.0..1.0`) | System Accent | **Solid only.** Overrides accent RGB |
| `.solid_border(r, g, b)` | `f32, f32, f32` (`0.0..1.0`) | Theme hairline | **Solid only.** Overrides 1 px hairline border RGB |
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

- `.set_mode(next_mode)`, `.set_subtitle(subtitle)`, `.place_in(r)`, `.set_glass_props(gp)`
- `.rect() -> LayoutRect`, `.core() -> SurfaceCore`, `.sync_from_active_core()`
- `.step(mut frame) -> bool` — Updates interactive springs; returns `true` and pushes a `ClickEvent` when clicked
- `.render(mut frame)` — Draws surface using `frame.glass_env()` / `frame.solid_env()`

## Defaults

`UiSurface.new(title)` initializes:

- **Mode:** `SurfaceMode::Solid` (`0`)
- **Geometry:** `(0.0, 0.0)`, `320.0 × 220.0` px, `corner_radius = 18.0` px, `MIN_SURFACE_DIM_PX = 44.0` px
- **Appearance:** Solid variant `SOLID_SURFACE_ELEVATED` (`3`), Glass variant `SURFACE_REGULAR` (`0`), `padding_preset = PAD_REGULAR` (`1`), `shape_kind = SHAPE_ROUNDED_RECT` (`0`), `font_family = 0`
- **State:** `subtitle = ""`, `interactive = false`, `disabled = false`, `loading = false`
- **Glass:** `GlassProps.default()` (`has_overrides() == false`), synced into `u.glass.cfg` whenever optical setters are called

## Glass vs. Solid

- **Solid (`vitro_solid.solid_surface`):** Opaque Sequoia panel fills (`Primary`, `Secondary`, `Prominent`, `Elevated`, `Plain`) drawn via `push_rect` with 1 px hairline border, top highlight, and elevation shadow. Supports `.solid_fill`, `.solid_accent`, and `.solid_border`.
- **Glass (`vitro_basic_glass.surface`):** Liquid Glass translucent panel (`SURFACE_REGULAR`, `SURFACE_CLEAR`, `SURFACE_PROMINENT`, `SURFACE_CHROME`, `SURFACE_IDENTITY`) drawn via `push_pill` with backdrop Kawase blur, SDF refraction, rim lighting, optional custom RGB tint, and smooth-min group unioning. Calling any Glass optical method immediately resolves into `u.glass.cfg`.

## Code Example

```blood
let card = vitro_ui.builder.surface("Telemetry")
    .id("telemetry_card")
    .subtitle("Live Frame Pacing")
    .size(420.0, 312.0)
    .at(100.0, 80.0)
    .radius(20.0)
    .padding_preset(2) // PAD_SPACIOUS
    .elevated()
    .refraction(36.0)
    .blur(0.80)
    .clarity(0.50)
    .glass()

// Inside frame loop:
let _ = card.step(mut frame)
card.render(mut frame)
```

---

← Previous: [TabBar](./tabbar.md) &nbsp;|&nbsp; [Component Index](./index.md) &nbsp;|&nbsp; Next: [Layout](./layout.md) →
