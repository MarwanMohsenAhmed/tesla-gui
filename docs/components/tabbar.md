[Vitro README](../../README.md) / [Docs](../README.md) / [Components](./index.md) / **TabBar**

# TabBar (`UiTabBar`)

- **Namespace:** `vitro_ui.tabbar`
- **Builder Factory:** `vitro_ui.builder.tabbar(tabs: Vec<TabItem>) -> UiTabBar`
- **Classic Constructors:** `tabbar_solid(...)`, `tabbar_glass(...)`, `tabbar_default(...)`
- **Item Type:** `vitro_basic.tabbar_core.TabItem { id: str, label: str, icon_kind: i32, badge_count: i32 }`
- **Core Escape Hatch:** `vitro_basic.tabbar_core.TabBarCore` via `.core()` / `.solid.core` / `.glass.core`

`UiTabBar` is a floating navigation bar with icon + label tabs, notification count badges, an optional detached search tab button, scroll-triggered minimize behavior, drag-scrubbing selection, and Liquid Glass droplet-neck physics.

## Props Table

### Core & Layout Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `UiTabBar.new(tabs)` | `Vec<TabItem>` | — | Creates a Solid tab bar (`id = "tabbar"`, `320.0 × 56.0`, `selected_index = 0`) |
| `.id(id)` | `str` | `"tabbar"` | Sets unique identifier used in `frame.events` |
| `.solid()` / `.glass()` / `.mode(m)` | `SurfaceMode` | `SurfaceMode::Solid` | Switches rendering twin between Solid and Glass |
| `.at(x, y)` | `f32, f32` | `(0.0, 0.0)` | Sets top-left origin |
| `.width(w)` / `.height(h)` / `.size(w, h)` | `f32` | `320.0 × 56.0` | Sets bar dimensions (min height `48.0` px, min tab width `56.0` px) |
| `.in_rect(r)` | `LayoutRect` | — | Sets origin and size from `r` |
| `.selected(idx)` | `i32` | `0` | Sets active tab index |
| `.tint_variant(v)` | `i32` (`0..3`) | `0` | Selects active tab tint variant |
| `.size_preset(sz)` | `i32` (`0..2`) | Inferred (`1` Regular) | `0` Compact (`48.0` px), `1` Regular (`56.0` px), `2` Large (`62.0` px) |
| `.disabled(d)` | `bool` | `false` | Disables tab switching |
| `.badges(show)` | `bool` | `true` | Shows or hides numeric notification badges on tabs |
| `.search_tab(enabled)` | `bool` | `false` | Adds a detached circular search tab (`TABBAR_SEARCH_GAP_PX = 10.0` px) |
| `.minimize_behavior(behavior)` | `i32` (`0..2`) | `0` (`TABBAR_MINIMIZE_NEVER`) | `0` Never, `1` On Scroll Down, `2` Automatic |
| `.minimized(m)` | `bool` | `false` | Collapses tab bar into minimized pill state |
| `.inner_pad(px)` | `f32` (`0.0..24.0` px) | `4.5` (`TABBAR_INNER_PAD_PX`) | Inner padding between bar capsule and active tab lens |
| `.text_dir(dir)` | `i32` | `0` | Text/layout direction (`0` LTR, `1` RTL) |
| `.font_family(ff)` | `i32` | `0` | Selects tab label font family index |
| `.label_scale(s)` | `f32` (`0.5..4.0`) | `1.02` (Regular) | Sets label text scale (`0.96` Compact, `1.02` Regular/Large) |
| `.reduce_motion(r)` | `bool` | `false` | Reduces lens/neck spring animations |
| `.reduce_transparency(r)` | `bool` | `false` | Increases bar opacity |
| `.increase_contrast(c)` | `bool` | `false` | Strengthens borders and active tab contrast |

### Mode-Specific & Glass Family Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `.shadow(enabled)` | `bool` | `true` | **Solid only.** Toggles two-layer Sequoia ambient + contact shadow |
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

- `.set_glass_props(gp)`, `.core() -> TabBarCore`
- `.step(mut frame) -> bool` — Returns `true` when selected tab changes and pushes a `ChangeEvent` (`int_val = c.selected_index`, `float_val = c.selected_index.to_f32()`)
- `.render(mut frame)` — Draws active twin

## Defaults

`UiTabBar.new(tabs)` initializes:

- **Mode:** `SurfaceMode::Solid` (`0`)
- **Geometry:** `(0.0, 0.0)`, `320.0 × 56.0` px (`TABBAR_HEIGHT_REGULAR`), `inner_pad_px = 4.5`, `min_tab_width_px = 56.0`, `search_gap_px = 10.0`, `min_hit_target_px = 44.0`
- **State:** `id = "tabbar"`, `selected_index = 0`, `tint_variant = 0`, `show_badges = true`, `has_search_tab = false`, `minimize_behavior = TABBAR_MINIMIZE_NEVER` (`0`), `minimized = false`

## Glass vs. Solid

- **Solid (`vitro_solid.solid_tabbar`):** Renders an opaque floating Sequoia capsule bar and opaque active tab indicator via `push_rect`, with crisp hairline border and two-layer shadow.
- **Glass (`vitro_basic_glass.tabbar`):** Renders a floating Liquid Glass capsule bar via `push_pill` with a gliding Liquid Lens selection capsule, `neck_spring` droplet-neck bridging for the detached search tab, adaptive backdrop contrast, and full `GlassProps` optical tuning.

## Code Example

```blood
let tabs: Vec<vitro_basic.tabbar_core.TabItem> = [
    vitro_basic.tabbar_core.TabItem { id: "home", label: "Home", icon_kind: 1, badge_count: 0 },
    vitro_basic.tabbar_core.TabItem { id: "inbox", label: "Inbox", icon_kind: 2, badge_count: 3 },
    vitro_basic.tabbar_core.TabItem { id: "settings", label: "Settings", icon_kind: 3, badge_count: 0 },
]

let nav = vitro_ui.builder.tabbar(tabs)
    .id("main_tabbar")
    .size(360.0, 56.0)
    .at(460.0, 640.0)
    .badges(true)
    .search_tab(true)
    .dispersion(5.0)
    .glass()

// Inside frame loop:
if nav.step(mut frame) {
    let active_tab = nav.core().selected_index
}
nav.render(mut frame)
```

---

← Previous: [Segmented](./segmented.md) &nbsp;|&nbsp; [Component Index](./index.md) &nbsp;|&nbsp; Next: [Surface](./surface.md) →
