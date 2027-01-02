[Vitro README](../README.md) / [Docs](./README.md) / **Getting Started**

# Getting Started with Vitro

> **Diátaxis Type:** Tutorial (learning-oriented)
> **What you will build:** You will verify the workspace, run the bundled `examples/counter` app, and write a clean dual-mode (Solid + Liquid Glass) Blood app using `vitro_ui.builder`.

---

## Prerequisites

Before starting, make sure you have:

- **Blood toolchain `0.0.28`** (`#de7e0ab5`) on your `PATH`
- **Python 3.11+** (to fetch and verify `wgpu-native`)
- **A C11 compiler**: MSVC or Clang/MinGW on Windows, GCC/Clang on Linux, or Xcode Command Line Tools on macOS

> [!NOTE]
> Native builds download pinned `wgpu-native v29.0.1.1` binaries (~13.5–16.3 MB depending on OS) with SHA-256 verification. For OS-specific packages (such as Wayland/X11 or Mesa Lavapipe on Linux), see [`docs/platforms.md`](./platforms.md).

---

## Step 1: Fetch `wgpu-native` and Verify the Workspace

Run these commands from the `tesla-gui/` directory:

```bash
# 1. Fetch pinned wgpu-native v29.0.1.1 for your host OS/architecture
python3 scripts/fetch_wgpu_native.py --target auto

# 2. Type-check all workspace packages
blood check

# 3. Run unit tests on the Blood VM
blood test --engine vm
```

When all tests pass, your toolchain and `vitro_ui` packages are ready.

---

## Step 2: Run the Bundled Counter Example

Build and launch `examples/counter` to see Vitro running on your GPU:

### Windows (PowerShell)

```powershell
blood build examples/counter --release -o vitro-counter.exe
$env:PATH = "$PWD\packages\vitro_host\vendor\wgpu\lib\windows-x86_64;$env:PATH"
.\vitro-counter.exe
```

### Linux (Bash)

```bash
blood build examples/counter --release -o vitro-counter
export LD_LIBRARY_PATH="$PWD/packages/vitro_host/vendor/wgpu/lib/linux-$(uname -m):${LD_LIBRARY_PATH:-}"
./vitro-counter
```

### macOS (Zsh / Bash)

```bash
blood build examples/counter --release -o vitro-counter
export DYLD_LIBRARY_PATH="$PWD/packages/vitro_host/vendor/wgpu/lib/macos-$(uname -m):${DYLD_LIBRARY_PATH:-}"
VITRO_BACKEND=metal ./vitro-counter
```

Once the window opens, try the built-in keyboard shortcuts:

| Key | Action |
| :--- | :--- |
| **`+` / `-`** (or Arrow keys) | Increment / decrement the counter |
| **`M`** or **`F6`** | Toggle live between **Solid** and **Liquid Glass** pipelines |
| **`T`** | Toggle **Dark** and **Light** themes |
| **`F`** or **`F7`** | Cycle FPS cap (`24` / `30` / `60` / `unlimited`) |
| **`S`** | Save a verified PNG screenshot |
| **`Esc`** | Quit |

---

## Step 3: Understand the Minimal Dual-Mode App Pattern

Every `vitro_ui` app follows four clean pieces:

1. **Create an `App`** with `vitro_ui.builder.app(title)` and configure initial size and mode (`.solid()` or `.glass()`).
2. **Solve layout geometry** with `UiLayout` (`align_center()`, `column()`, `row()`) so window resizes stay deterministic.
3. **Construct widgets** with fluent builder chains (`surface()`, `button()`, `toggle()`, etc.) and `.in_rect(slot)` / `.mode(mode)`.
4. **Drive the frame loop** in `app.run { mut frame => ... }`:
   - Handle `frame.resized()` and `frame.mode_changed`.
   - Call `.step(mut frame)` on interactive widgets to update springs and collect click/change events.
   - Call `frame.begin_draw()`, then `.render(mut frame)` on each widget.

Here is a complete, minimal dual-mode app following the exact API in `examples/counter/src/main.blood`:

```blood
namespace my_vitro_app.main

pub fn main() -> u8 {
    provide { std.sys.Host } {
        provide { vitro_host.host.VitroHost } {
            let app = vitro_ui.builder.app("Hello Vitro")
                .size(800, 520)
                .solid()

            let mode = app.frame.mode()

            // 1. Solve centered card + 2-button row
            let root = vitro_ui.builder.align_center().at(0.0, 0.0).size(800.0, 520.0)
            let card_r = root.align_child(420.0, 260.0)

            let btn_row = vitro_ui.builder.row()
                .at(card_r.x, card_r.y + 168.0)
                .size(card_r.w, 44.0)
                .spacing(16.0)
                .main_center()
                .cross_center()
            let slots = btn_row.solve_equal(2, 132.0, 44.0)

            // 2. Build widgets
            let card = vitro_ui.builder.surface("Hello Vitro")
                .id("card_main")
                .subtitle("Press M to switch Solid / Glass")
                .in_rect(card_r)
                .elevated()
                .mode(mode)

            let btn_add = vitro_ui.builder.button("Count +1")
                .id("btn_add")
                .prominent()
                .in_rect(slots[0])
                .mode(mode)

            let btn_reset = vitro_ui.builder.button("Reset")
                .id("btn_reset")
                .destructive()
                .in_rect(slots[1])
                .mode(mode)

            let count: i64 = 0

            // 3. Run interactive loop
            app.run { mut frame =>
                if frame.mode_changed {
                    let next = frame.mode()
                    card.set_mode(next)
                    btn_add.set_mode(next)
                    btn_reset.set_mode(next)
                }

                let _ = card.step(mut frame)
                if btn_add.step(mut frame) { count += 1 }
                if btn_reset.step(mut frame) { count = 0 }

                frame.begin_draw()
                card.render(mut frame)
                btn_add.render(mut frame)
                btn_reset.render(mut frame)
                frame.draw_text_centered(
                    card_r.x, card_r.y + 84.0, card_r.w, 56.0,
                    2.8, "${count}", 1.0,
                )
            }
        }
    }
}
```

---

## Step 4: Test Without a Window (Headless Verification)

You can verify rendering and capture golden PNGs in CI or headless terminals using `--headless`:

```bash
./vitro-counter --headless --out snapshots
```

To benchmark every combination of render mode (`solid`, `glass`) and FPS cap (`24`, `30`, `60`, `unlimited`), pass `--measure-all`:

```bash
./vitro-counter --headless --measure-all --out snapshots
```

---

## Next Steps

- Customize Liquid Glass optics, presets, and SDF group merging in [**Styling, Liquid Glass & Themes**](./styling-and-glass.md).
- Explore all 12 widgets in the [**Component Reference Index**](./components/index.md).
- Learn how Vitro achieves 0% idle GPU and zero-fork portability in [**Architecture & Rendering Pipeline**](./architecture.md).
