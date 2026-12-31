# Vitro (`tesla-gui`) — v0.7.0

GPU-accelerated Liquid Glass UI component library written in **Blood** (`v0.0.28`) with a C11 + `wgpu-native` host (`Vulkan` / `DX12` / `Metal`).

## What's New in v0.7.0
- **Review-8 Fixes**:
  - Repositioned `SearchField` / draggable pill so the expanded popover never overlaps the draggable pill at `1280x720` or `1920x1080`.
  - Exact sub-character horizontal scroll (`scroll_x`) in `TextField` with host-side UV glyph & rect clipping so text, caret, and selection stay pixel-aligned inside the viewport.
  - Cleared `key_shift` / `key_ctrl` on `WM_KILLFOCUS` and `WM_CAPTURECHANGED`.
  - Deduplicated `sf_global` registration in `SceneRegistry` (`73` unique nodes, `0` duplicates).
  - Real clipboard (`Ctrl+C`/`V`/`X`, Win32 `CF_UNICODETEXT` + headless fallback) and multi-step undo/redo (`Ctrl+Z`/`Y`).
  - Renamed embedded font atlas header guard to `VITRO_EMBEDDED_FONT_ATLAS_HEADER_H` (fixes `VITRO_FONT_ATLAS_H` macro collision).
  - Preserved `TextField` / `SearchField` editor state (`text`, `caret`, `selection`, `scroll_x`, `focused`, `recent`, `undo`/`redo`) across window resizes.
  - Compressed PNG golden snapshots (`~573–598 KB` each vs. `8.0 MB` raw).
- **Runtime Font Switcher**:
  - Embedded **Inter Regular** (SIL OFL 1.1) and **Noto Sans Regular** (Google Fonts, SIL OFL 1.1) in a unified `512x512` R8 alpha atlas with exact per-family advance metrics and a live `Inter | Noto Sans` toggle in the Inspector.
  - Arabic / non-Latin glyph shaping and BiDi/RTL layout remain explicitly deferred until the library stabilizes (`text_dir` architecture kept open).
- **4 New Liquid Glass Components (12 Total)**:
  - **Component #9 — `GlassStepper`** (`src/stepper.blood`): minus/plus glass capsule, spring value morph, hold-to-repeat with acceleration, min/max/step, disabled ends.
  - **Component #10 — `Menu`** (`src/menu.blood`): droplet-merging (`group_id=1`) glass popover, icon/shortcut/checkmark/submenu/separator/disabled rows, keyboard navigation (`Up`/`Down`/`Enter`/`Space`/`Esc`), outside-click dismiss with reverse droplet.
  - **Component #11 — `Toolbar`** (`src/toolbar.blood`): floating glass toolbar hosting buttons + search trigger, automatic overflow into `Menu` (`"..."`) when narrow, freedom-mode aware (`Dock`/`Stack H`/`Stack V`/`Grid`/`Free`).
  - **Component #12 — `NavigationSidebar`** (`src/sidebar.blood`): glass sidebar list with sections, badges, `LiquidLens` droplet sliding between rows via spring, and spring collapse to `54px` icon rail.

## Build & Verify
```bash
# Type-check & unit tests (Blood VM)
blood check
blood test --engine vm

# Native release build & headless 1080p verification
blood build --release -o vitro-glasssurface-spike
LD_LIBRARY_PATH="$PWD/vendor/wgpu/lib" ./vitro-glasssurface-spike --headless --out snapshots
```
