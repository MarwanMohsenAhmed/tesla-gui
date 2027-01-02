[Vitro README](../../README.md) / [Docs](../README.md) / [Components](./index.md) / **Layout**

# Layout (`UiLayout`)

- **Namespace:** `vitro_ui.layout`
- **Builder Factories:** `vitro_ui.builder.column()`, `row()`, `stack()`, `align_center()`, `padding_all(px)`, `spacer(min_px, flex)` (plus `UiLayout.align(alignment)`, `UiLayout.padding(insets)`)
- **Item Helpers:** `vitro_ui.builder.item(w, h)`, `vitro_ui.builder.item_flex(w, h, flex)`
- **Classic Constructors:** `column_solid(...)`, `row_solid(...)`, `stack_solid(...)`, `spacer_solid(...)`, `padding_solid(...)`, `align_solid(...)`
- **Core Escape Hatch:** `vitro_basic.layout_core.LayoutCore` via `.core()` / `.solid.core` / `.glass.core`

`UiLayout` provides all six foundational layout containers—**Column**, **Row**, **Stack**, **Spacer**, **Padding**, and **Align**—with deterministic flexbox-style child rect solving, 9-point alignment, optional Solid or Liquid Glass backdrop cards, child clipping, and RTL mirroring.

## Props Table

### Container Constructors & Core Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `UiLayout.column()` | — | `spacing = 12.0`, `MAIN_START`, `CROSS_START` | Creates a vertical Column container (`LAYOUT_COLUMN = 0`) |
| `UiLayout.row()` | — | `spacing = 12.0`, `MAIN_START`, `CROSS_CENTER` | Creates a horizontal Row container (`LAYOUT_ROW = 1`) |
| `UiLayout.stack()` | — | `ALIGN_CENTER` (`4`) | Creates a layered Stack container (`LAYOUT_STACK = 2`) |
| `UiLayout.spacer(min_px, flex)` | `f32, f32` | — | Creates a flexible Spacer (`LAYOUT_SPACER = 3`) |
| `UiLayout.padding(insets)` | `EdgeInsets` | — | Creates a Padding container (`LAYOUT_PADDING = 4`) |
| `UiLayout.align(alignment)` / `align_center()` | `i32` (`0..8`) | `4` (`ALIGN_CENTER`) | Creates a 9-point Align container (`LAYOUT_ALIGN = 5`) |
| `.id(id)` | `str` | Kind name (e.g. `"column"`) | Sets unique identifier |
| `.solid()` / `.glass()` / `.mode(m)` | `SurfaceMode` | `SurfaceMode::Solid` | Switches optional backdrop twin between Solid and Glass |
| `.at(x, y)` | `f32, f32` | `(0.0, 0.0)` | Sets container top-left origin |
| `.width(w)` / `.height(h)` / `.size(w, h)` | `f32` | `0.0 × 0.0` | Sets container outer bounds |
| `.in_rect(r)` | `LayoutRect` | — | Sets container bounds from `r` |
| `.spacing(px)` | `f32` | `12.0` | Gap in pixels between children in Row/Column |
| `.pad(insets)` / `.pad_all(px)` / `.pad_xy(h, v)` | `EdgeInsets` / `f32` | `insets_zero()` | Sets inner padding insets |
| `.main_align(a)` | `i32` (`0..5`) | `0` (`MAIN_START`) | `0` Start, `1` Center, `2` End, `3` SpaceBetween, `4` SpaceAround, `5` SpaceEvenly |
| `.main_center()` / `.main_space_between()` | — | — | Shorthands for `MAIN_CENTER` (`1`) and `MAIN_SPACE_BETWEEN` (`3`) |
| `.cross_align(a)` | `i32` (`0..3`) | `0` (`CROSS_START`) / `1` (`CROSS_CENTER` in Row) | `0` Start, `1` Center, `2` End, `3` Stretch |
| `.cross_center()` / `.cross_stretch()` | — | — | Shorthands for `CROSS_CENTER` (`1`) and `CROSS_STRETCH` (`3`) |
| `.alignment(a)` | `i32` (`0..8`) | `0` (`ALIGN_TOP_LEFT`) / `4` in Stack | 9-point anchor: `0` TopLeft … `4` Center … `8` BottomRight |
| `.backdrop(show)` | `bool` | `false` | Draws a Solid or Liquid Glass panel behind the container bounds |
| `.radius(r)` | `f32` (`0.0..64.0` px) | `16.0` | Corner radius for backdrop and clipping |
| `.clip(enabled)` | `bool` | `false` | Enables child bounds clipping |
| `.rtl(enabled)` | `bool` | `false` | Reverses horizontal flow for right-to-left locales |
| `.visible(v)` | `bool` | `true` | Toggles container visibility |

### Mode-Specific & Glass Family Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `.solid_fill(r, g, b)` | `f32, f32, f32` (`0.0..1.0`) | Theme token | **Solid only.** Overrides opaque backdrop fill RGB when `.backdrop(true)` |
| `.group(group_id, smooth_min_k)` | `i32`, `f32` (`0.0..64.0`) | `0`, `0.0` | **Glass only.** Joins an SDF smooth-min merge group when `.backdrop(true)` |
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

### Solver & Frame Methods

- `.place_in(r)` — Updates container bounds at runtime (e.g., on window resize)
- `.content_rect() -> LayoutRect` — Returns bounds inset by `.padding`
- `.solve(items: [LayoutItem]) -> Vec<LayoutRect>` — Solves child slots for Column, Row, or Stack
- `.solve_equal(count: i32, item_w: f32, item_h: f32) -> Vec<LayoutRect>` — Solves `count` equal-sized child slots
- `.align_child(child_w: f32, child_h: f32) -> LayoutRect` — Solves a single child rect using the 9-point `.alignment`
- `.render(mut frame)` — Syncs mode & theme and renders the backdrop (when `.backdrop(true)`)

## Defaults

- **Mode:** `SurfaceMode::Solid` (`0`), `show_backdrop = false`
- **Geometry:** `(0.0, 0.0)`, `0.0 × 0.0` px until sized via `.size(...)` or `.in_rect(...)`, `corner_radius = 16.0` px, `spacing = 12.0` px, `padding = insets_zero()`
- **Alignment:** `Column` defaults to `MAIN_START` + `CROSS_START`; `Row` defaults to `MAIN_START` + `CROSS_CENTER`; `Stack` and `align_center()` default to `ALIGN_CENTER` (`4`)
- **Flags:** `clip_children = false`, `rtl = false`, `visible = true`

## Glass vs. Solid

- **Layout Math:** Child geometry solving (`.solve`, `.solve_equal`, `.align_child`, `.content_rect`) is **100% identical** between Solid and Glass modes, guaranteeing zero layout shift when toggling modes at runtime.
- **Backdrop Rendering:** When `.backdrop(false)` (default), neither mode emits draw calls. When `.backdrop(true)`, Solid (`vitro_solid.solid_layout`) draws an opaque Sequoia panel via `push_rect` (supporting `.solid_fill`), whereas Glass (`vitro_basic_glass.layout`) draws a Liquid Glass backdrop via `push_pill` supporting `GLASS_LAYOUT_*` presets, `GlassProps` optical tuning, custom RGB tint, and `.group(id, k)`.

## Code Example

```blood
// Center a 420x312 card in a 1280x720 window and lay out 3 buttons in a row
let root = vitro_ui.builder.align_center()
    .at(0.0, 0.0)
    .size(1280.0, 720.0)

let card_rect = root.align_child(420.0, 312.0)

let panel = vitro_ui.builder.column()
    .id("panel_col")
    .in_rect(card_rect)
    .pad_all(20.0)
    .spacing(16.0)
    .radius(20.0)
    .backdrop(true)
    .rim(1.40)
    .glass()

let btn_row = vitro_ui.builder.row()
    .at(card_rect.x, card_rect.y + 166.0)
    .size(card_rect.w, 44.0)
    .spacing(20.0)
    .main_center()
    .cross_center()

let slots = btn_row.solve_equal(3, 96.0, 44.0)
// Place buttons into slots[0], slots[1], slots[2], then render backdrop:
panel.render(mut frame)
```

---

← Previous: [Surface](./surface.md) &nbsp;|&nbsp; [Component Index](./index.md) &nbsp;|&nbsp; Next: [TextLabel](./text_label.md) →
