[Vitro README](../../README.md) / [Docs](../README.md) / [Components](./index.md) / **TextField**

# TextField (`UiTextField`)

- **Namespace:** `vitro_ui.textfield`
- **Builder Factory:** `vitro_ui.builder.textfield(placeholder: str) -> UiTextField`
- **Classic Constructors:** `textfield_solid(...)`, `textfield_glass(...)`, `textfield_default(...)`
- **Core Escape Hatch:** `vitro_basic.textfield_core.TextFieldCore` via `.core()` / `.solid.core` / `.glass.core`

`UiTextField` is a single-line text input supporting placeholder text, cursor blinking, selection, double-click word selection, 64-step undo/redo history, password masking (`.secure`), pill styling, validation error state, and RTL/LTR text direction.

## Props Table

### Core & Layout Props

| Method | Parameters / Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `UiTextField.new(placeholder)` | `placeholder: str` | — | Creates a Solid text field (`id = "textfield"`, `220.0 × 36.0`, empty text) |
| `.id(id)` | `str` | `"textfield"` | Sets unique identifier used in `frame.events` |
| `.text(text)` | `str` | `""` | Sets initial or updated input string |
| `.placeholder(ph)` | `str` | Constructor arg | Sets placeholder hint text shown when empty |
| `.solid()` / `.glass()` / `.mode(m)` | `SurfaceMode` | `SurfaceMode::Solid` | Switches rendering twin between Solid and Glass |
| `.at(x, y)` | `f32, f32` | `(0.0, 0.0)` | Sets top-left origin |
| `.width(w)` / `.height(h)` / `.size(w, h)` | `f32` | `220.0 × 36.0` | Sets field dimensions (min `88.0 × 28.0` px) |
| `.in_rect(r)` | `LayoutRect` | — | Sets origin and size from `r` |
| `.disabled(d)` | `bool` | `false` | Disables text editing and focus |
| `.error(e)` | `bool` | `false` | Enables destructive error ring/border styling |
| `.max_length(len)` | `i32` (`>= 0`) | `120` | Maximum character count |
| `.secure(enabled)` | `bool` | `false` | Masks characters for password entry |
| `.pill(enabled)` | `bool` | `false` | Uses full capsule pill rounding |
| `.text_dir(dir)` | `i32` | `0` | Text direction (`0` LTR, `1` RTL) |
| `.font_family(ff)` | `i32` | `0` | Selects text font family index |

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

- `.place_in(r)`, `.set_glass_props(gp)`, `.core() -> TextFieldCore`
- `.step(mut frame) -> bool` — Returns `true` when text changes and pushes a `ChangeEvent` (`bool_val = text.len() > 0`, `int_val = text.len()`)
- `.render(mut frame)` — Draws active twin

## Defaults

`UiTextField.new(placeholder)` initializes:

- **Mode:** `SurfaceMode::Solid` (`0`)
- **Identity & Text:** `id = "textfield"`, `text = ""`, `placeholder = placeholder`, `max_length = 120`
- **Geometry:** `(0.0, 0.0)`, `220.0 × 36.0` px (`TEXTFIELD_DEFAULT_HEIGHT = 36.0`, min `88.0 × 28.0`)
- **State:** `disabled = false`, `error = false`, `secure_mode = false`, `is_pill = false`, `text_dir = 0`, `font_family = 0`
- **Editing Timings:** `TEXTFIELD_UNDO_CAP = 64`, `TEXTFIELD_UNDO_COALESCE_SEC = 0.60`, `TEXTFIELD_DBLCLICK_SEC = 0.38`, `TEXTFIELD_BLINK_PERIOD_SEC = 0.54`

## Glass vs. Solid

- **Solid (`vitro_solid.solid_textfield`):** Renders an opaque Sequoia input well with 1 px hairline border, focus ring, error highlight, and optional two-layer shadow (`.shadow(bool)`) using `push_rect` only.
- **Glass (`vitro_basic_glass.textfield`):** Renders a translucent Liquid Glass input capsule/well via `push_pill` with backdrop blur, refraction, specular rim, customizable material preset, and smooth-min group unioning. Custom `.tint_rgb(...)` propagates to both twins' accent/tint channels.

## Code Example

```blood
let tf_pass = vitro_ui.builder.textfield("Enter password")
    .id("tf_password")
    .secure(true)
    .pill(true)
    .max_length(64)
    .size(260.0, 38.0)
    .at(120.0, 400.0)
    .tint_alpha(0.30)
    .glass()

// Inside frame loop:
if tf_pass.step(mut frame) {
    let current_text = tf_pass.core().text
}
tf_pass.render(mut frame)
```

---

← Previous: [Stepper](./stepper.md) &nbsp;|&nbsp; [Component Index](./index.md) &nbsp;|&nbsp; Next: [SearchField](./searchfield.md) →
