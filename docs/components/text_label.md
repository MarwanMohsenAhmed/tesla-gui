[Vitro README](../../README.md) / [Docs](../README.md) / [Components](./index.md) / **TextLabel**

# TextLabel (`UiTextLabel`)

- **Namespace:** `vitro_ui.text_label`
- **Builder Factory:** `vitro_ui.builder.text_label(text: str) -> UiTextLabel`
- **Classic Constructors:** `text_label_solid(...)`, `text_label_glass(...)`
- **Core Escape Hatch:** `vitro_basic.text_label_core.TextLabelCore` via `.core()` / `.solid.core` / `.glass.core`

`UiTextLabel` renders single-line or multi-line typography using Apple HIG-inspired semantic text styles (LargeTitle through Caption), semantic color tones, alignment, overflow handling (clip, ellipsis, wrap), RTL support, and an optional Solid or Liquid Glass pill chip backdrop.

## Props Table

### Core & Layout Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `UiTextLabel.new(text)` | `text: str` | — | Creates a Solid label (`id = text`, `240.0 × 28.0`, `TEXT_STYLE_LARGE_TITLE = 0`) |
| `.id(id)` | `str` | Same as `text` | Sets unique identifier |
| `.text(text)` | `str` | Constructor arg | Updates displayed text string |
| `.solid()` / `.glass()` / `.mode(m)` | `SurfaceMode` | `SurfaceMode::Solid` | Switches rendering twin between Solid and Glass |
| `.at(x, y)` | `f32, f32` | `(0.0, 0.0)` | Sets top-left origin |
| `.width(w)` / `.height(h)` / `.size(w, h)` | `f32` | `240.0 × 28.0` | Sets text layout bounding box |
| `.in_rect(r)` | `LayoutRect` | — | Sets bounding box from `r` |
| `.style(text_style)` | `i32` (`0..5`) | `0` (`TEXT_STYLE_LARGE_TITLE`) | `0` LargeTitle, `1` Title, `2` Headline, `3` Body, `4` Subheadline, `5` Caption |
| `.scale(s)` | `f32` (`0.0..8.0`) | `0.0` (uses style default) | Explicit text scale override (`0.0` = automatic) |
| `.font_family(ff)` | `i32` | `0` | Selects font family index |
| `.align(a)` | `i32` (`0..2`) | `0` (`TEXT_ALIGN_LEADING`) | `0` Leading, `1` Center, `2` Trailing |
| `.valign(v)` | `i32` (`0..2`) | `1` (`TEXT_VALIGN_CENTER`) | `0` Top, `1` Center, `2` Bottom |
| `.overflow(mode)` | `i32` (`0..2`) | `1` (`OVERFLOW_ELLIPSIS`) | `0` Clip, `1` Ellipsis, `2` Wrap |
| `.max_lines(n)` | `i32` (`>= 0`) | `1` | Maximum wrapped lines (`0` = unlimited) |
| `.line_spacing(px)` | `f32` (`0.0..48.0` px) | `5.0` | Vertical spacing between wrapped lines |
| `.padding_xy(px, py)` | `f32, f32` (`0.0..64.0` px) | `(0.0, 0.0)` | Inner padding inside bounds (useful with `.chip(true)`) |
| `.radius(r)` | `f32` (`0.0..64.0` px) | `10.0` | Corner radius for chip backdrop |
| `.tone(t)` | `i32` (`0..5`) | `0` (`TONE_PRIMARY`) | `0` Primary, `1` Secondary, `2` Tertiary, `3` Accent, `4` Destructive, `5` Success |
| `.opacity(a)` | `f32` (`0.0..1.0`) | `1.0` | Text opacity multiplier |
| `.color_rgb(r, g, b)` | `f32, f32, f32` (`0.0..1.0`) | Theme tone color | Enables custom text RGB (`use_custom_color = true`) |
| `.rtl(enabled)` | `bool` | `false` | Enables right-to-left alignment/layout |
| `.disabled(d)` | `bool` | `false` | Renders label in disabled muted state |
| `.chip(enabled)` | `bool` | `false` | Wraps label in a pill/chip backdrop (Solid or Liquid Glass) |

### Mode-Specific & Glass Family Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `.text_shadow(enabled)` | `bool` | `true` | **Glass only.** Adds subtle contrast legibility shadow behind glyphs over bright/refractive glass |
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

- `.place_in(r)`, `.set_glass_props(gp)`, `.core() -> TextLabelCore`
- `.render(mut frame)` — Automatically syncs `frame.surface_mode` and `frame.light_theme`, then draws active twin

## Defaults

`UiTextLabel.new(text)` initializes:

- **Mode:** `SurfaceMode::Solid` (`0`)
- **Geometry:** `(0.0, 0.0)`, `240.0 × 28.0` px, `padding_x = 0.0`, `padding_y = 0.0`, `corner_radius = 10.0` px
- **Typography:** `text_style = TEXT_STYLE_LARGE_TITLE` (`0`), `scale_override = 0.0`, `align = TEXT_ALIGN_LEADING` (`0`), `valign = TEXT_VALIGN_CENTER` (`1`), `overflow = OVERFLOW_ELLIPSIS` (`1`), `max_lines = 1`, `line_spacing_px = 5.0`
- **Appearance:** `tone = TONE_PRIMARY` (`0`), `opacity = 1.0`, `chip_backdrop = false`, `clear_text_shadow = true` (Glass), `rtl = false`, `disabled = false`

## Glass vs. Solid

- **Solid (`vitro_solid.solid_text_label`):** Renders crisp theme-adapted text against Solid appearances; when `.chip(true)` is enabled, draws an opaque Sequoia rounded chip (`push_rect` only).
- **Glass (`vitro_basic_glass.text_label`):** Renders adaptive-luminance ink with optional `.text_shadow(true)` for legibility over photography/glass; when `.chip(true)` is enabled, renders a refractive Liquid Glass pill badge (`push_pill`) configured by `GlassProps`.

## Code Example

```blood
let status_chip = vitro_ui.builder.text_label("Live • 60 FPS")
    .id("lbl_status")
    .style(vitro_basic.text_label_core.TEXT_STYLE_CAPTION)
    .align(vitro_basic.text_label_core.TEXT_ALIGN_CENTER)
    .size(140.0, 28.0)
    .at(24.0, 24.0)
    .padding_xy(10.0, 4.0)
    .radius(14.0)
    .chip(true)
    .text_shadow(true)
    .clarity(0.60)
    .glass()

// Inside frame loop:
status_chip.render(mut frame)
```

---

← Previous: [Layout](./layout.md) &nbsp;|&nbsp; [Component Index](./index.md) &nbsp;|&nbsp; Next: [Image](./image.md) →
