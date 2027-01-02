[Vitro README](../README.md) / [Docs](./README.md) / **Styling, Liquid Glass & Themes**

# Styling, Liquid Glass & Themes

> **Diátaxis Type:** How-To Guide (task-oriented)
> **Covers:** Runtime Solid/Glass switching, `GlassProps` presets & optical overrides, SDF smooth-min group merging, Solid theme overrides, Dark/Light themes, and `vitro_render.cfg` pacing.

---

## 1. Switch Between Solid and Liquid Glass at Runtime

Every `vitro_ui` widget holds both a `.solid` (`vitro_solid`) and `.glass` (`vitro_basic_glass`) rendering twin backed by the same `vitro_basic` core struct. Switching modes copies core state without resetting layout or losing focus/value.

### Per-Widget Mode Selection

```blood
// Default is Solid (zero glass GPU cost)
let btn_solid = vitro_ui.builder.button("Save").solid()

// Opt in to Liquid Glass
let btn_glass = vitro_ui.builder.button("Launch").glass()

// Or pass a dynamic SurfaceMode
let btn_dyn = vitro_ui.builder.button("Apply").mode(frame.mode())
```

### Syncing All Widgets on Hotkey (`M` / `F6`)

`Frame.begin()` handles the built-in `M` / `F6` mode-cycle hotkey and sets `frame.mode_changed = true`:

```blood
if frame.mode_changed {
    let next = frame.mode()
    card.set_mode(next)
    btn_inc.set_mode(next)
    toggle_step.set_mode(next)
}
```

> [!TIP]
> You can also start an app directly in either mode via CLI (`--mode solid` or `--mode glass`), environment variable (`VITRO_RENDER_MODE=glass`), or `vitro_render.cfg`.

---

## 2. Apply Reusable `GlassProps` Presets

Instead of repeating optical parameters on every widget, pass a built-in `GlassProps` bundle via `.glass_props(...)`. Untouched fields stay unmarked so base `GlassSurfaceConfig` defaults are preserved bit-for-bit.

| Factory (`vitro_ui.builder`) | Material Preset | Optical Character |
| :--- | :--- | :--- |
| `glass_props()` | `MATERIAL_REGULAR` (`0`) | Neutral default (zero override flags) |
| `glass_regular()` | `MATERIAL_REGULAR` (`0`) | Balanced frosted refraction |
| `glass_clear()` | `MATERIAL_CLEAR` (`1`) | `blur = 0.36`, `tint = 0.10`, `clarity = 0.65` — high transparency |
| `glass_prominent()` | `MATERIAL_PROMINENT` (`2`) | `tint = 0.38`, `rim = 1.35` — strong accent presence |
| `glass_chrome()` | `MATERIAL_CHROME` (`3`) | `blur = 0.72`, `rim = 1.25` — toolbar / chrome surfaces |
| `glass_frosted()` | — | `refraction = 18.0`, `blur = 0.86`, `dispersion = 2.0`, `tint = 0.32`, `clarity = 0.18` |
| `glass_crystal()` | — | `refraction = 40.0`, `blur = 0.28`, `rim = 1.55`, `dispersion = 6.5`, `clarity = 0.78` |

```blood
let crystal_blue = vitro_ui.builder.glass_crystal()
    .tint_rgba(0.14, 0.52, 1.0, 0.34)

let btn_launch = vitro_ui.builder.button("Launch")
    .prominent()
    .glass_props(crystal_blue)
    .glass()
```

---

## 3. Fine-Tune Individual Optical Parameters

Every `vitro_ui` component exposes the full set of chainable optical overrides:

| Method | Range | Base Default | Effect |
| :--- | :--- | :--- | :--- |
| `.refraction(px)` | `0.0..60.0` px | `26.0` | Edge-concentrated backdrop distortion |
| `.blur(mix)` | `0.0..1.0` | `0.62` | Half-res Dual-Kawase backdrop blur blend |
| `.rim(intensity)` | `0.0..2.0` | `1.15` | Dual-lobe directional specular highlight |
| `.dispersion(px)` | `0.0..12.0` px | `3.5` | Chromatic RGB edge dispersion spread |
| `.tint_alpha(a)` | `0.0..0.6` | `0.22` | Glass tint opacity |
| `.tint_rgb(r, g, b)` | `0.0..1.0` each | `(0.14, 0.52, 1.00)` | Custom RGB tint color |
| `.tint_rgba(r, g, b, a)` | RGB + Alpha | — | Shorthand for `.tint_rgb` + `.tint_alpha` |
| `.clarity(bias)` | `0.0..1.0` | `0.35` | Interior clarity vs. frost balance |
| `.bevel(px)` | `4.0..64.0` px | `18.0` | SDF rim bevel thickness |
| `.glass_preset(id)` | `0..4` | `0` | `0` Regular, `1` Clear, `2` Prominent, `3` Chrome, `4` LiquidLens |

```blood
let hero_card = vitro_ui.builder.surface("Now Playing")
    .size(420.0, 280.0)
    .radius(24.0)
    .refraction(34.0)
    .blur(0.76)
    .rim(1.40)
    .dispersion(4.5)
    .clarity(0.45)
    .glass()
```

---

## 4. Merge Adjacent Glass Controls with SDF Smooth-Min (`.group`)

To fuse nearby Liquid Glass controls (such as toolbar buttons or floating pill clusters) with a seamless organic meniscus instead of hard borders, assign them the same non-zero `group_id` and a `smooth_min_k` blend radius (`0.0..64.0`):

```blood
let btn_prev = vitro_ui.builder.button("Prev")
    .at(320.0, 620.0)
    .width(96.0)
    .group(7, 14.0)
    .glass()

let btn_play = vitro_ui.builder.button("Play")
    .prominent()
    .at(424.0, 620.0)
    .width(108.0)
    .group(7, 14.0)
    .glass()
```

The shader merges all pills sharing `group_id = 7` in a single analytical SDF pass (`fs_group` / `smin_poly_g`).

---

## 5. Customize Solid Mode Colors & Shadows

When rendering in **Solid** mode (`vitro_solid`), widgets emit `push_rect` calls only (`pill_count == 0`). You can override theme tokens on `UiButton`, `UiSurface`, and `UiLayout`:

```blood
let action_btn = vitro_ui.builder.button("Publish")
    .solid()
    .solid_fill(0.11, 0.14, 0.20)
    .solid_accent(0.22, 0.74, 0.97)
    .solid_border(0.28, 0.34, 0.45)
```

For input and navigation controls (`UiTextField`, `UiSearchField`, `UiSegmented`, `UiTabBar`, `UiSlider`, `UiStepper`, `UiToggle`), use `.shadow(false)` when placing controls inside flat elevated cards where extra drop shadows would feel heavy.

---

## 6. Toggle Dark & Light Themes

Call `frame.toggle_theme()` inside your frame loop (or pass `.light(true)` when constructing `App`). All `vitro_ui` widgets automatically sync `frame.light_theme` inside `.step(mut frame)` and `.render(mut frame)`:

```blood
let app = vitro_ui.builder.app("Theme Demo")
    .size(1024, 640)
    .light(false) // Dark theme by default
```

---

## 7. Configure FPS Caps & Render Defaults

Control render mode and frame pacing from three layers (highest precedence first):

1. **CLI Flags**: `--mode solid|glass`, `--fps 24|30|60|unlimited`, `--backend auto|vulkan|d3d12|metal`
2. **Environment Variables**: `VITRO_RENDER_MODE`, `VITRO_FPS_CAP`, `VITRO_BACKEND` (see [`docs/platforms.md`](./platforms.md))
3. **Config File (`vitro_render.cfg`)**: Loaded automatically via `vitro_host.render_config.load_config_file(...)`

> [!NOTE]
> On the Web host (`packages/vitro_host/web`), pass query parameters instead: `?mode=glass&fps=60`. Setting `fps=0` (`unlimited`) runs at the browser's `requestAnimationFrame` VSync ceiling.
