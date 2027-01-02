[Vitro README](../../README.md) / [Docs](../README.md) / **Components (12)**

# Vitro Component Documentation Index

Welcome to the English reference documentation for the **12 core UI components** in `vitro_ui` (Blood + wgpu). Every component exposes a unified builder-chain API (`vitro_ui.builder`), dual **Solid** and **Glass** rendering twins, shared `GlassProps` optical overrides, frame-scoped events (`vitro_ui.app.Frame`), and a direct escape hatch to its underlying `vitro_basic` core state.

## Component Catalog (12)

| Component | Struct | Builder Factory | Default Mode | Default Size (px) | Doc |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Button** | `UiButton` | `vitro_ui.builder.button(label)` | Solid | `120.0 × 44.0` (`size = 2`) | [button.md](./button.md) |
| **Image** | `UiImage` | `vitro_ui.builder.image(source_path)` | Solid | `160.0 × 120.0` | [image.md](./image.md) |
| **Layout** | `UiLayout` | `column()`, `row()`, `stack()`, `align_center()`, `padding_all(px)`, `spacer(min, flex)` | Solid | `0.0 × 0.0` (container-sized) | [layout.md](./layout.md) |
| **SearchField** | `UiSearchField` | `vitro_ui.builder.searchfield(placeholder)` | Solid | `160.0` collapsed / `240.0` expanded × `36.0` | [searchfield.md](./searchfield.md) |
| **Segmented** | `UiSegmented` | `vitro_ui.builder.segmented(items)` | Solid | `240.0 × 34.0` | [segmented.md](./segmented.md) |
| **Slider** | `UiSlider` | `vitro_ui.builder.slider(label)` | Solid | `220.0` width (`track_h = 6.0`, hit `44.0`) | [slider.md](./slider.md) |
| **Stepper** | `UiStepper` | `vitro_ui.builder.stepper(label)` | Solid | `112.0 × 36.0` | [stepper.md](./stepper.md) |
| **Surface** | `UiSurface` | `vitro_ui.builder.surface(title)` | Solid | `320.0 × 220.0` | [surface.md](./surface.md) |
| **TabBar** | `UiTabBar` | `vitro_ui.builder.tabbar(tabs)` | Solid | `320.0 × 56.0` | [tabbar.md](./tabbar.md) |
| **TextLabel** | `UiTextLabel` | `vitro_ui.builder.text_label(text)` | Solid | `240.0 × 28.0` | [text_label.md](./text_label.md) |
| **TextField** | `UiTextField` | `vitro_ui.builder.textfield(placeholder)` | Solid | `220.0 × 36.0` | [textfield.md](./textfield.md) |
| **Toggle** | `UiToggle` | `vitro_ui.builder.toggle(label)` | Solid | Regular preset (`44.0` min hit target) | [toggle.md](./toggle.md) |

## Surface Modes: Solid vs. Glass

All 12 components use `vitro_ui.mode.SurfaceMode` to switch seamlessly between two rendering twins while preserving shared core state:

| Aspect | Solid Mode (`SURFACE_MODE_SOLID = 0`) | Glass Mode (`SURFACE_MODE_GLASS = 1`) |
| :--- | :--- | :--- |
| **Default** | Yes (`vitro_ui.mode.default_mode()`) | Opt-in via `.glass()`, `.mode(vitro_ui.mode.glass())`, or `Frame` mode |
| **Package** | `vitro_solid` | `vitro_basic_glass` |
| **Visual Language** | macOS Sequoia / iOS 18 opaque fills, 1 px hairline borders, subtle top highlight, two-layer elevation + contact shadows | macOS 26 Tahoe / iOS 26 Liquid Glass with 2-pass half-res Kawase blur, SDF edge refraction, chromatic dispersion, and dual-lobe specular rims |
| **GPU Pipeline** | Emits `push_rect` only (`pill_count == 0`, zero Glass GPU cost) | Emits `push_pill` through the Liquid Glass shader compositor |
| **Mode Switching** | Copies active `core` state between `.solid` and `.glass` twins on switch | Same; `step(mut frame)` automatically syncs component mode to `frame.surface_mode` |

## Shared Glass Family Declaration (`vitro_ui.glass.GlassProps`)

Every component accepts `.glass_props(gp)` as well as direct optical chain methods (`.refraction`, `.blur`, `.rim`, `.dispersion`, `.tint_alpha`, `.tint_rgb`, `.tint_rgba`, `.clarity`, `.bevel`, `.glass_preset`). When no override flags are set (`has_overrides() == false`), `resolve(base)` returns the base `GlassSurfaceConfig` unchanged bit-for-bit.

### Built-in `GlassProps` Presets

| Factory (`vitro_ui.builder` / `GlassProps`) | Preset | Key Overrides |
| :--- | :--- | :--- |
| `glass_props()` / `GlassProps.default()` | `MATERIAL_REGULAR` (`0`) | No override flags set (preserves base defaults) |
| `glass_regular()` / `GlassProps.regular()` | `MATERIAL_REGULAR` (`0`) | `preset = 0` |
| `glass_clear()` / `GlassProps.clear()` | `MATERIAL_CLEAR` (`1`) | `blur = 0.36`, `tint = 0.10`, `clarity = 0.65` |
| `glass_prominent()` / `GlassProps.prominent()` | `MATERIAL_PROMINENT` (`2`) | `tint = 0.38`, `rim = 1.35` |
| `glass_chrome()` / `GlassProps.chrome()` | `MATERIAL_CHROME` (`3`) | `blur = 0.72`, `rim = 1.25` |
| `glass_frosted()` / `GlassProps.frosted()` | — | `refraction = 18.0`, `blur = 0.86`, `rim = 1.05`, `dispersion = 2.0`, `tint = 0.32`, `clarity = 0.18` |
| `glass_crystal()` / `GlassProps.crystal()` | — | `refraction = 40.0`, `blur = 0.28`, `rim = 1.55`, `dispersion = 6.5`, `tint = 0.12`, `clarity = 0.78` |

## Core Escape Hatch & Frame Lifecycle

- **Core access**: Call `.core()` on any `Ui*` component to read a clone of its active `vitro_basic` core struct, or mutate `.solid.core` / `.glass.core` directly and call `.sync_from_active_core()` where available.
- **Per-frame update & draw**: Interactive components provide `.step(mut frame) -> bool` (which syncs `frame.surface_mode`, updates physics/input, sets `frame.ui_consumed`, and records events in `frame.events`) and `.render(mut frame)`. Display/layout components (`UiTextLabel`, `UiLayout`) provide `.render(mut frame)`.
