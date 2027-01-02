[Vitro README](../../README.md) / [Docs](../README.md) / [Components](./index.md) / **Image**

# Image (`UiImage`)

- **Namespace:** `vitro_ui.image`
- **Builder Factory:** `vitro_ui.builder.image(source_path: str) -> UiImage`
- **Classic Constructors:** `image_solid(...)`, `image_glass(...)`
- **Core Escape Hatch:** `vitro_basic.image_core.ImageCore` via `.core()` / `.solid.core` / `.glass.core`

`UiImage` displays raster or procedural artwork with five content-fit modes (Contain, Cover, Fill, None, ScaleDown), three clipping shapes (RoundedRect, Capsule, Circle), optional Glass/Solid border frames, alt-text badge overlay, and optional click interactivity.

## Props Table

### Core & Layout Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `UiImage.new(source_path)` | `source_path: str` | — | Creates a Solid image (`id = "image"`, `160.0 × 120.0`, radius `12.0`, `FIT_CONTAIN`) |
| `.id(id)` | `str` | `"image"` | Sets unique identifier used in `frame.events` |
| `.alt(alt_text)` | `str` | `""` | Sets accessibility alt text (and optional alt badge label) |
| `.solid()` / `.glass()` / `.mode(m)` | `SurfaceMode` | `SurfaceMode::Solid` | Switches rendering twin between Solid and Glass |
| `.at(x, y)` | `f32, f32` | `(0.0, 0.0)` | Sets top-left origin |
| `.width(w)` / `.height(h)` / `.size(w, h)` | `f32` | `160.0 × 120.0` | Sets display bounds (min `MIN_IMAGE_DIM_PX = 24.0` px) |
| `.in_rect(r)` | `LayoutRect` | — | Sets bounds from `r` |
| `.radius(r)` | `f32` | `12.0` | Sets corner radius in pixels |
| `.fit(content_mode)` | `i32` (`0..4`) | `0` (`FIT_CONTAIN`) | `0` Contain, `1` Cover, `2` Fill, `3` None, `4` ScaleDown |
| `.shape(shape_kind)` | `i32` (`0..2`) | `0` (`SHAPE_ROUNDED_RECT`) | `0` Rounded Rect, `1` Capsule, `2` Circle |
| `.align_xy(ax, ay)` | `f32, f32` (`0.0..1.0`) | `(0.5, 0.5)` | Alignment anchor within bounds when letterboxing or cropping |
| `.opacity(a)` | `f32` (`0.0..1.0`) | `1.0` | Image opacity multiplier |
| `.clip(enabled)` | `bool` | `true` | Clips artwork to shape/bounds |
| `.frame(enabled, inset_px)` | `bool`, `f32` (`0.0..32.0` px) | `true`, `4.0` | Enables or disables decorative outer frame and its inset |
| `.alt_badge(show)` | `bool` | `false` | Displays a compact alt-text badge overlay |
| `.interactive(b)` | `bool` | `false` | Enables hover/click interaction |
| `.disabled(d)` | `bool` | `false` | Disables interaction and dims image |
| `.accent_rgb(r, g, b)` | `f32, f32, f32` (`0.0..1.0`) | Default accent | Sets procedural/accent tint RGB |

### Glass Family Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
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

- `.place_in(r)`, `.set_glass_props(gp)`, `.core() -> ImageCore`
- `.step(mut frame) -> bool` — Syncs mode & theme, updates hover/click state; returns `true` and pushes a `ClickEvent` when clicked (requires `.interactive(true)`)
- `.render(mut frame)` — Draws active twin

## Defaults

`UiImage.new(source_path)` initializes:

- **Mode:** `SurfaceMode::Solid` (`0`)
- **Geometry:** `(0.0, 0.0)`, `160.0 × 120.0` px, `corner_radius = 12.0` px, `align_x = 0.5`, `align_y = 0.5`
- **Content & Shape:** `content_mode = FIT_CONTAIN` (`0`), `shape_kind = SHAPE_ROUNDED_RECT` (`0`), `opacity = 1.0`, `load_state = IMAGE_STATE_READY` (`2`), `artwork_kind = ARTWORK_LANDSCAPE` (`0`)
- **Frame:** `frame_enabled = true`, `frame_inset_px = 4.0` px

## Glass vs. Solid

- **Solid (`vitro_solid.solid_image`):** Renders the image with an opaque Sequoia frame and 1 px hairline border (`push_rect` only, zero Glass GPU cost). Switching modes preserves `core` and `frame_enabled`.
- **Glass (`vitro_basic_glass.image`):** Renders the image inside a Liquid Glass bezel frame (`push_pill` with Kawase blur, refraction, and specular rim when `frame_enabled == true`), using `u.glass.cfg` resolved from `GlassProps`. `.tint_rgb` and `.tint_alpha` also synchronize into `core.use_tint` / `core.tint_alpha` across both twins.

## Code Example

```blood
let hero = vitro_ui.builder.image("assets/cover.png")
    .id("img_hero")
    .alt("Hero banner")
    .size(320.0, 180.0)
    .at(80.0, 96.0)
    .fit(vitro_basic.image_core.FIT_COVER)
    .radius(16.0)
    .frame(true, 6.0)
    .interactive(true)
    .blur(0.70)
    .glass()

// Inside frame loop:
if hero.step(mut frame) {
    // handle image click
}
hero.render(mut frame)
```

---

← Previous: [TextLabel](./text_label.md) &nbsp;|&nbsp; [Component Index](./index.md)
