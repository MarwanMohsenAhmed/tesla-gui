# Parked Components (Excluded from Build)

This folder holds components beyond the active core framework set (`surface` + 8 core interactive controls: `button`, `toggle`, `slider`, `segmented`, `stepper`, `tabbar`, `textfield`, `searchfield`). Nothing in `parked/` is included in `workspace.blood`.

## Contents

- `vitro_solid_extra/` — 6 unmigrated Solid components moved out of `packages/vitro_solid/src/` along with their legacy shared token resolver:
  - `badge/` (`solid_badge.blood`, `solid_badge_meta.blood`)
  - `inspector_panel/` (`solid_inspector_panel.blood`, `solid_inspector_panel_meta.blood`)
  - `list/` (`solid_list.blood`, `solid_list_meta.blood`)
  - `menu/` (`solid_menu.blood`, `solid_menu_meta.blood`)
  - `sidebar/` (`solid_sidebar.blood`, `solid_sidebar_meta.blood`)
  - `toolbar/` (`solid_toolbar.blood`, `solid_toolbar_meta.blood`)
  - `shared_solid/solid_tokens_active.blood` (monolithic token file only referenced by the 6 parked components above)
- `components_staging_SUMMARY.md` — Inventory of previously staged catalog components (moved from `components_staging/SUMMARY.md`).
