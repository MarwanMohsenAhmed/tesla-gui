[Vitro README](../README.md) / **Documentation Hub**

# Vitro Documentation Hub (`v0.10.0`)

Welcome to the official documentation for **Vitro (`tesla-gui`)** — the GPU-accelerated Liquid Glass & Solid UI library for **Blood (`0.0.28`)** across Windows, Linux, macOS, and Web (WebGPU).

This documentation is organized using the [**Diátaxis**](https://diataxis.fr) framework so you can jump straight to the right kind of guide depending on whether you are learning, solving a task, looking up an API, or studying the engine internals.

---

## Documentation Map

| Quadrant | Goal | Documents |
| :--- | :--- | :--- |
| **Tutorials** *(Learning-oriented)* | Build your first working dual-mode Vitro app step by step | • [**Getting Started**](./getting-started.md) — Install prerequisites, run `examples/counter`, and build a Solid + Liquid Glass app |
| **How-To Guides** *(Task-oriented)* | Solve specific styling, optical tuning, and deployment tasks | • [**Styling, Liquid Glass & Themes**](./styling-and-glass.md) — Runtime mode switching, `GlassProps` presets, SDF group merging, themes, and FPS caps<br>• [**Web Host & WASM32 Guide**](../packages/vitro_host/web/README.md) — Build for WASM32, serve locally, and run Playwright WebGPU tests |
| **Reference** *(Information-oriented)* | Look up exact component props, platform flags, and shader contracts | • [**Component Reference Index (12)**](./components/index.md) — Props, defaults, Solid vs. Glass behavior, and Blood snippets for all 12 `vitro_ui` components<br>• [**Multi-Platform Developer & Ops Guide**](./platforms.md) — Support matrix, prerequisites, build commands, env vars, and CI matrix<br>• [**WebGPU & WGSL Conformance Spec**](../packages/vitro_host/shaders/WEBGPU_CONFORMANCE.md) — 5 canonical shaders, C-to-WGSL struct layout, and limits |
| **Explanation** *(Understanding-oriented)* | Understand why Vitro is designed the way it is | • [**Architecture & Rendering Pipeline**](./architecture.md) — 4-layer zero-fork architecture, 2-mode Solid/Glass compositor, 64×64 tile-hash damage, 0% idle GPU, and spring physics |

---

## Recommended Reading Paths

### 1. New to Vitro?
1. Follow [**Getting Started**](./getting-started.md) to fetch `wgpu-native` and run `examples/counter`.
2. Skim the [**Component Reference Index**](./components/index.md) to see all 12 dual-mode widgets.
3. Read [**Styling, Liquid Glass & Themes**](./styling-and-glass.md) when you want to customize optical glass effects or add runtime Solid/Glass switching.

### 2. Building Cross-Platform Apps?
1. Check the [**Multi-Platform Guide**](./platforms.md) for OS-specific toolchain setup, `VITRO_BACKEND`, `VITRO_RENDER_MODE`, and `VITRO_FPS_CAP`.
2. Use the [**Web Host Guide**](../packages/vitro_host/web/README.md) to target WASM32 + Browser WebGPU without changing a single line of Blood UI code.

### 3. Extending the Engine or Shaders?
1. Read [**Architecture & Rendering Pipeline**](./architecture.md) for the package dependency graph, PAL boundary, and damage-tracking design.
2. Consult the [**WebGPU & WGSL Conformance Spec**](../packages/vitro_host/shaders/WEBGPU_CONFORMANCE.md) before modifying any GPU uniform/storage struct or `.wgsl` shader.

---

## Quick Links to All 12 Components

| Controls | Text Input | Navigation | Containers & Display |
| :--- | :--- | :--- | :--- |
| [Button (`UiButton`)](./components/button.md) | [TextField (`UiTextField`)](./components/textfield.md) | [Segmented (`UiSegmented`)](./components/segmented.md) | [Surface (`UiSurface`)](./components/surface.md) |
| [Toggle (`UiToggle`)](./components/toggle.md) | [SearchField (`UiSearchField`)](./components/searchfield.md) | [TabBar (`UiTabBar`)](./components/tabbar.md) | [Layout (`UiLayout`)](./components/layout.md) |
| [Slider (`UiSlider`)](./components/slider.md) | | | [TextLabel (`UiTextLabel`)](./components/text_label.md) |
| [Stepper (`UiStepper`)](./components/stepper.md) | | | [Image (`UiImage`)](./components/image.md) |
