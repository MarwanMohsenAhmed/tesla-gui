[Vitro README](../../README.md) / [Docs](../README.md) / [Components](./index.md) / **SearchField**

# SearchField (`UiSearchField`)

- **Namespace:** `vitro_ui.searchfield`
- **Builder Factory:** `vitro_ui.builder.searchfield(placeholder: str) -> UiSearchField`
- **Classic Constructors:** `searchfield_solid(...)`, `searchfield_glass(...)`, `searchfield_default(...)`
- **Core Escape Hatch:** `vitro_basic.searchfield_core.SearchFieldCore` via `.core()` / `.solid.core` / `.glass.core`

`UiSearchField` is a pill-shaped search bar built on `TextFieldCore` with spring-animated collapse/expand width transitions, leading search icon, clear/cancel actions, and a recent-searches dropdown popover.

## Props Table

### Core & Layout Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `UiSearchField.new(placeholder)` | `placeholder: str` | — | Creates a Solid search field (`id = "searchfield"`, `160.0` collapsed → `240.0` expanded × `36.0`) |
| `.id(id)` | `str` | `"searchfield"` | Sets unique identifier used in `frame.events` |
| `.placeholder(ph)` | `str` | Constructor arg | Updates placeholder text |
| `.text(text)` | `str` | `""` | Sets current search query text |
| `.solid()` / `.glass()` / `.mode(m)` | `SurfaceMode` | `SurfaceMode::Solid` | Switches rendering twin between Solid and Glass |
| `.at(x, y)` | `f32, f32` | `(0.0, 0.0)` | Sets top-left origin |
| `.width(w)` | `f32` | `160.0` / `240.0` | Sets both collapsed and expanded widths to `w` |
| `.widths(collapsed_w, expanded_w)` | `f32, f32` | `160.0`, `240.0` | Sets separate collapsed and focused-expanded widths (min `120.0`) |
| `.height(h)` | `f32` | `36.0` | Sets search pill height (min `32.0`) |
| `.in_rect(r)` | `LayoutRect` | — | Sets origin `(r.x, r.y)`, fixed width `r.w`, and height `r.h` |
| `.disabled(d)` | `bool` | `false` | Disables search input |
| `.max_length(len)` | `i32` (`>= 0`) | `80` | Maximum query length |
| `.recent_popover(show, max_items)` | `bool`, `i32` (`>= 0`) | `true`, `4` | Toggles recent-searches popover and maximum visible rows |
| `.popover_header(header)` | `str` | `"Recent Searches"` | Sets popover section header text |
| `.popover_radius(r)` | `f32` (`0.0..48.0` px) | `14.0` | Sets corner radius of the recent-searches popover |
| `.font_family(ff)` | `i32` | `0` | Selects text font family index |

### Mode-Specific & Glass Family Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `.shadow(enabled)` | `bool` | `true` | **Solid only.** Toggles two-layer Sequoia ambient + contact shadow |
| `.popover_neck(k)` | `f32` (`0.0..48.0`) | `22.0` | **Glass only.** Controls SDF droplet-neck smooth-min bridge connecting the pill to its popover |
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

- `.set_glass_props(gp)`, `.core() -> SearchFieldCore`
- `.step(mut frame) -> bool` — Returns `true` on query change/submit and pushes a `ChangeEvent` (`bool_val = c.just_submitted`, `int_val = c.field.text.len()`)
- `.render(mut frame)` — Draws active twin (pill + recent popover when active)

## Defaults

`UiSearchField.new(placeholder)` initializes:

- **Mode:** `SurfaceMode::Solid` (`0`)
- **Geometry:** `(0.0, 0.0)`, `collapsed_width = 160.0` px (`min 120.0`), `expanded_width = 240.0` px, `height = 36.0` px (`min 32.0`), `is_pill = true`, `left_pad_extra = 22.0` px
- **Text & Popover:** `id = "searchfield"`, `max_length = 80`, `show_recent_popover = true`, `max_recent_items = 4`, `popover_header_text = "Recent Searches"`, `popover_radius = 14.0` px
- **Glass Popover Neck:** `popover_neck_k = 22.0`, `material_preset = MATERIAL_REGULAR` (`0`)

## Glass vs. Solid

- **Solid (`vitro_solid.solid_searchfield`):** Renders an opaque Sequoia pill and detached opaque recent-searches popover card with 1 px hairline borders and two-layer shadows via `push_rect`.
- **Glass (`vitro_basic_glass.searchfield`):** Renders a Liquid Glass search pill and frosted glass popover bridged by an organic SDF droplet neck (`.popover_neck(k)`) via `push_pill`, plus full `GlassProps` optical controls and smooth-min group unioning.

## Code Example

```blood
let sf_docs = vitro_ui.builder.searchfield("Search docs...")
    .id("sf_docs")
    .widths(160.0, 280.0)
    .at(120.0, 450.0)
    .recent_popover(true, 6)
    .popover_header("Recent")
    .popover_radius(18.0)
    .popover_neck(14.0)
    .clarity(0.62)
    .glass()

// Inside frame loop:
if sf_docs.step(mut frame) && sf_docs.core().just_submitted {
    let query = sf_docs.core().submitted_query
}
sf_docs.render(mut frame)
```

---

← Previous: [TextField](./textfield.md) &nbsp;|&nbsp; [Component Index](./index.md) &nbsp;|&nbsp; Next: [Segmented](./segmented.md) →
