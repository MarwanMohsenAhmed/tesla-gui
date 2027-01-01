# Staged components summary (not in build)

Parked for later cleanup. Active studio uses 8 core kinds. Each entry: file, lines, public structs, key public functions.

## alert.blood (2124 lines)
- Structs: AlertAction, GlassAlertState, ConfirmationAction, ConfirmationDialogState
- Key fns: alert_action, alert_new, set_alert_env, set_alert_group, set_alert_material, set_alert_tint, set_alert_rtl, set_alert_content, set_alert_text_field, set_alert_secure_field

## app_scene.blood (491 lines)
- Structs: WindowState, AppState
- Key fns: scene_phase_name, window_new, window_titlebar_height, window_safe_area, window_content_rect, window_resize, window_set_phase, window_did_phase_change, window_is_animating, update_window

## avatar.blood (1014 lines)
- Structs: GlassAvatarState
- Key fns: avatar_extract_initials, avatar_tier_diameter, avatar_resolve_radius, avatar_hit_bounds, avatar_hit_test, avatar_edge_distance, avatar_badge_anchor, avatar_stack_offset_x, is_avatar_animating, avatar_damage_rect

## badge.blood (805 lines)
- Structs: GlassBadgeState
- Key fns: badge_format_count, badge_tier_height, badge_tier_dot_diameter, badge_tier_text_scale, badge_role_rgb, badge_is_effectively_visible, badge_display_label, effective_badge_bounds, badge_compute_anchored_pos, badge_edge_distance

## color_picker.blood (926 lines)
- Structs: ColorSwatch, ColorPickerState
- Key fns: hsv_to_rgb, rgb_to_hsv, color_to_hex, color_picker_new, set_color_picker_env, set_color_picker_group, set_color_picker_material, set_color_picker_tint, set_color_picker_rtl, set_color_picker_window_active

## command_palette.blood (1012 lines)
- Structs: CommandEntry, CommandPaletteState
- Key fns: command_fuzzy_score, command_entry, command_entry_disabled, command_palette_new, add_command, set_command_palette_env, set_command_palette_group, set_command_palette_material, enable_command_palette_custom_tint, clear_command_palette_custom_tint

## container.blood (1505 lines)
- Structs: GlassEffectContainerConfig, GlassEffectContainer
- Key fns: default_container_config, container_new, container_begin_frame, container_compute_smooth_min_k, rect_edge_distance, container_accumulate_bounds, container_sync_button_pair, container_sync_surface_and_button, container_is_animating, container_damage_rect

## date_picker.blood (865 lines)
- Structs: DatePickerState
- Key fns: is_leap_year, days_in_month, day_of_week, month_name, month_short, weekday_short, date_picker_new, set_date_picker_env, set_date_picker_group, set_date_picker_material

## disclosure.blood (1605 lines)
- Structs: DisclosureItem, DisclosureGroupState, PageControlState
- Key fns: disclosure_item, disclosure_group_new, set_disclosure_env, set_disclosure_group, set_disclosure_material, set_disclosure_tint, set_disclosure_rtl, set_disclosure_summary, set_disclosure_selected_item, add_disclosure_item

## drag_and_drop.blood (940 lines)
- Structs: DragItem, DragAndDropState
- Key fns: drag_item, drag_item_locked, drag_drop_new, add_drag_item, set_drag_drop_env, set_drag_drop_group, set_drag_drop_material, enable_drag_drop_custom_tint, clear_drag_drop_custom_tint, set_drag_drop_layout_direction

## empty_state.blood (703 lines)
- Structs: EmptyStateState
- Key fns: empty_icon_glyph, empty_state_new, empty_state_search, set_empty_state_env, set_empty_state_group, set_empty_state_material, enable_empty_state_custom_tint, clear_empty_state_custom_tint, set_empty_state_layout_direction, set_empty_state_density

## error_state.blood (937 lines)
- Structs: ErrorStateState
- Key fns: error_severity_name, error_style_name, error_state_new, set_error_state_env, set_error_state_group, set_error_state_material, enable_error_state_custom_tint, clear_error_state_custom_tint, set_error_state_layout_direction, set_error_state_details

## focus_ring.blood (455 lines)
- Structs: FocusNode, FocusRingState, FocusRingManager
- Key fns: focus_ring_new, focus_manager_new, focus_manager_clear_nodes, focus_manager_register, focus_manager_register_ex, focus_manager_set_focus_by_id, focus_ring_should_show, focus_ring_set_target, focus_ring_clear, focus_ring_is_animating

## form.blood (1376 lines)
- Structs: FormSection, FormFieldRow, FormVisibleRange, GlassFormState
- Key fns: form_section_ex, form_section, form_row_ex, form_row, form_new, set_form_env, set_form_style, set_form_group, set_form_material, set_form_scroll_edge_style

## gauge.blood (1155 lines)
- Structs: GlassGaugeState
- Key fns: gauge_format_value, gauge_is_circular, gauge_tier_diameter, gauge_normalized, gauge_sample_color, effective_gauge_bounds, gauge_hit_bounds, gauge_hit_test, gauge_edge_distance, is_gauge_animating

## grid.blood (1195 lines)
- Structs: GridItemCell, GridLayoutMetrics, GridVisibleRange, GlassGridState
- Key fns: grid_cell_ex, grid_cell, grid_new, set_grid_env, set_grid_orientation, set_grid_sizing_mode, set_grid_selection_mode, set_grid_group, set_grid_material, set_grid_scroll_edge_style

## group.blood (278 lines)
- Structs: -
- Key fns: mode_name, update_group_freedom

## inspector_full_backup.blood (1562 lines)
- Structs: InspectorState
- Key fns: inspector_new, fmt_f32_2, studio_canvas_bounds, update_and_draw_studio_toolbar, update_and_draw_studio_sidebar, update_and_draw_studio_inspector, draw_studio_status_bar, format_toast_box_for, format_toast_box

## inspector_panel.blood (1268 lines)
- Structs: InspectorTab, InspectorSection, InspectorRow, InspectorPanelState
- Key fns: inspector_tab, inspector_section, inspector_row_toggle, inspector_row_slider, inspector_row_stepper, inspector_row_enum, inspector_row_color, inspector_row_info, inspector_panel_new, present_inspector

## layout.blood (506 lines)
- Structs: Point, Size, Rect, EdgeInsets, StackChild, GeometryProxy
- Key fns: rect_make, insets_zero, insets_all, insets_symmetric, rect_inset, rect_contains, rect_union, stack_item, stack_spacer, stack_weighted_spacer

## list.blood (1504 lines)
- Structs: ListItem, ListVisibleRange, GlassListState
- Key fns: list_item_ex, list_item, list_new, set_list_env, set_list_style, set_list_selection_mode, set_list_group, set_list_material, set_list_scroll_edge_style, set_list_tint

## main_full_backup.blood (769 lines)
- Structs: -
- Key fns: default_pill_pos, build_demo_buttons, searchfield_layout, textfield_layout, build_demo_searchfield, build_demo_textfield, toolbar_layout, menu_layout, stepper_layout, sidebar_layout

## menu.blood (1558 lines)
- Structs: MenuItem, MenuState
- Key fns: is_destructive_menu_item, menu_shortcut_matches, menu_item, menu_new, set_menu_env, set_menu_group, set_menu_material, set_menu_tint, set_menu_rtl, set_menu_auto_fit

## menu_bar.blood (930 lines)
- Structs: MenuBarEntry, MenuBarStatusItem, MenuBarState
- Key fns: menu_bar_entry, menu_bar_status_item, menu_bar_new, set_menu_bar_env, set_menu_bar_group, set_menu_bar_material, set_menu_bar_tint, set_menu_bar_rtl, set_menu_bar_show_background, reposition_menu_bar

## meta_tests_full_backup.blood (1887 lines)
- Structs: -
- Key fns: -

## navigation_stack.blood (946 lines)
- Structs: NavRouteEntry, NavToolbarAction, NavigationStackState
- Key fns: nav_route_ex, nav_route, nav_toolbar_action, nav_stack_new, set_nav_stack_env, set_nav_stack_group, set_nav_stack_material, set_nav_stack_tint, set_nav_stack_rtl, set_nav_stack_window_active

## picker.blood (792 lines)
- Structs: PickerOption, PickerState
- Key fns: picker_option_ex, picker_option, picker_new, set_picker_env, set_picker_group, set_picker_material, set_picker_tint, set_picker_rtl, set_picker_window_active, set_picker_style

## popover.blood (1650 lines)
- Structs: PopoverAction, GlassPopoverState, GlassTooltipState
- Key fns: popover_action, popover_new, set_popover_env, set_popover_group, set_popover_material, set_popover_tint, set_popover_rtl, set_popover_anchor, set_popover_content, add_popover_action

## progress.blood (1009 lines)
- Structs: GlassProgressState
- Key fns: progress_format_percent, progress_tier_thickness, progress_tier_circular_diameter, progress_semantic_rgb, progress_normalized, effective_progress_bounds, progress_hit_bounds, progress_hit_test, progress_edge_distance, progress_spinner_tick_changed

## sandbox_full_backup.blood (4813 lines)
- Structs: SandboxNode, SandboxDocument, SandboxRuntime
- Key fns: is_bright_backdrop_at, all_component_kinds, kind_group, palette_group_label, component_kind_indices_in_group, kind_prefix, kind_short_label, meta_for_kind, make_node_of_kind, sandbox_default_doc

## scroll_view.blood (589 lines)
- Structs: ScrollEdgeEffectConfig, ScrollViewState
- Key fns: default_scroll_edge_effect, scroll_view_new, scroll_max_x, scroll_max_y, rubber_band_offset, scroll_to_offset, scroll_ensure_visible, scroll_v_thumb_rect, scroll_h_thumb_rect, scroll_view_bounds

## searchfield.blood (728 lines)
- Structs: SearchFieldState
- Key fns: effective_searchfield_widths, effective_searchfield_height, searchfield_preset_height, searchfield_new, reposition_searchfield, set_searchfield_material, set_searchfield_tint, set_searchfield_size_preset, is_searchfield_animating, popover_rect

## settings_window.blood (1406 lines)
- Structs: SettingsPane, SettingsRow, SettingsWindowState
- Key fns: settings_pane, settings_row_toggle, settings_row_slider, settings_row_picker, settings_row_button, settings_target_height, settings_window_new, present_settings_window, dismiss_settings_window, select_settings_pane

## sheet.blood (1351 lines)
- Structs: SheetAction, GlassSheetState
- Key fns: sheet_action, sheet_detent_fraction, sheet_new, set_sheet_env, set_sheet_group, set_sheet_material, set_sheet_tint, set_sheet_rtl, set_sheet_content, add_sheet_action

## sidebar.blood (1459 lines)
- Structs: SidebarItem, NavigationSidebarState
- Key fns: sidebar_item_ex, sidebar_item, sidebar_new, set_sidebar_env, set_sidebar_group, set_sidebar_material, set_sidebar_tint, set_sidebar_rtl, set_sidebar_window_active, set_sidebar_disabled

## skeleton.blood (491 lines)
- Structs: SkeletonState
- Key fns: skeleton_preset_name, skeleton_new, set_skeleton_env, set_skeleton_group, set_skeleton_material, enable_skeleton_custom_tint, clear_skeleton_custom_tint, set_skeleton_layout_direction, set_skeleton_preset, set_skeleton_shimmer_style

## solid_alert.blood (1542 lines)
- Structs: SolidAlertAction, SolidAlertState
- Key fns: solid_alert_action, solid_alert_new, set_solid_alert_env, set_solid_alert_variant, set_solid_alert_tint, set_solid_alert_window_active, set_solid_alert_rtl, set_solid_alert_content, set_solid_alert_text_field, set_solid_alert_secure_field

## solid_app_scene.blood (707 lines)
- Structs: SolidWindowState, SolidAppState
- Key fns: solid_scene_phase_name, solid_window_new, solid_window_titlebar_height, solid_window_safe_area, solid_window_content_rect, solid_window_concentric_inner_radius, solid_window_resize, solid_window_set_phase, solid_window_did_phase_change, solid_window_is_animating

## solid_avatar.blood (937 lines)
- Structs: SolidAvatarState
- Key fns: solid_avatar_extract_initials, solid_avatar_tier_diameter, solid_avatar_resolve_radius, solid_avatar_hit_bounds, solid_avatar_hit_test, solid_avatar_badge_anchor, solid_avatar_stack_offset_x, is_solid_avatar_animating, solid_avatar_damage_rect, solid_avatar_damage_rect_with_pad

## solid_color_picker.blood (1296 lines)
- Structs: SolidColorSwatch, SolidColorPickerState
- Key fns: hsv_to_rgb, rgb_to_hsv, color_to_hex, solid_color_picker_new, set_solid_color_picker_env, set_solid_color_picker_variant, set_solid_color_picker_tint, set_solid_color_picker_rtl, set_solid_color_picker_window_active, set_solid_color_picker_disabled

## solid_command_palette.blood (1145 lines)
- Structs: SolidCommandEntry, SolidCommandPaletteState
- Key fns: solid_command_fuzzy_score, solid_command_entry, solid_command_entry_disabled, solid_command_palette_new, add_solid_command, set_solid_command_palette_env, set_solid_command_palette_variant, set_solid_command_palette_window_active, enable_solid_command_palette_custom_tint, clear_solid_command_palette_custom_tint

## solid_confirmation.blood (1268 lines)
- Structs: SolidConfirmationAction, SolidConfirmationState
- Key fns: solid_confirmation_action, solid_confirmation_new, set_solid_confirmation_env, set_solid_confirmation_variant, set_solid_confirmation_tint, set_solid_confirmation_window_active, set_solid_confirmation_rtl, set_solid_confirmation_anchor, add_solid_confirmation_action, present_solid_confirmation

## solid_date_picker.blood (1332 lines)
- Structs: SolidDatePickerState
- Key fns: is_leap_year, days_in_month, day_of_week, month_name, month_short, weekday_short, solid_date_picker_new, set_solid_date_picker_env, set_solid_date_picker_variant, set_solid_date_picker_tint

## solid_disclosure.blood (1152 lines)
- Structs: SolidDisclosureItem, SolidDisclosureState
- Key fns: solid_disclosure_item, solid_disclosure_new, set_solid_disclosure_env, set_solid_disclosure_variant, set_solid_disclosure_tint, set_solid_disclosure_window_active, set_solid_disclosure_rtl, set_solid_disclosure_summary, set_solid_disclosure_selected_item, add_solid_disclosure_item

## solid_drag_and_drop.blood (1083 lines)
- Structs: SolidDragItem, SolidDragAndDropState
- Key fns: solid_drag_item, solid_drag_item_locked, solid_drag_drop_new, add_solid_drag_item, set_solid_drag_drop_env, set_solid_drag_drop_variant, set_solid_drag_drop_window_active, enable_solid_drag_drop_custom_tint, clear_solid_drag_drop_custom_tint, set_solid_drag_drop_layout_direction

## solid_empty_state.blood (843 lines)
- Structs: SolidEmptyStateState
- Key fns: solid_empty_icon_glyph, solid_empty_state_new, solid_empty_state_search, set_solid_empty_state_env, set_solid_empty_state_variant, set_solid_empty_state_window_active, enable_solid_empty_state_custom_tint, clear_solid_empty_state_custom_tint, set_solid_empty_state_layout_direction, set_solid_empty_state_density

## solid_error_state.blood (1106 lines)
- Structs: SolidErrorStateState
- Key fns: solid_error_severity_name, solid_error_style_name, solid_error_state_new, set_solid_error_state_env, set_solid_error_state_variant, set_solid_error_state_window_active, enable_solid_error_state_custom_tint, clear_solid_error_state_custom_tint, set_solid_error_state_layout_direction, set_solid_error_state_details

## solid_focus_ring.blood (577 lines)
- Structs: SolidFocusNode, SolidFocusRingState, SolidFocusRingManager
- Key fns: solid_focus_ring_new, solid_focus_manager_new, solid_focus_manager_clear_nodes, solid_focus_manager_register, solid_focus_ring_should_show, solid_focus_ring_set_target, solid_focus_manager_set_focus_by_id, solid_focus_ring_clear, solid_focus_ring_is_animating, solid_focus_ring_bounds

## solid_form.blood (1526 lines)
- Structs: SolidFormSection, SolidFormFieldRow, SolidFormVisibleRange, SolidFormState
- Key fns: solid_form_section_ex, solid_form_section, solid_form_row_ex, solid_form_row, default_solid_form_sections, default_solid_form_rows, solid_form_new, set_solid_form_env, set_solid_form_variant, set_solid_form_style

## solid_gauge.blood (1055 lines)
- Structs: SolidGaugeState
- Key fns: solid_gauge_format_value, solid_gauge_is_circular, solid_gauge_tier_diameter, solid_gauge_normalized, solid_gauge_sample_color, effective_solid_gauge_bounds, solid_gauge_hit_bounds, solid_gauge_hit_test, is_solid_gauge_animating, solid_gauge_damage_rect

## solid_grid.blood (1332 lines)
- Structs: SolidGridCell, SolidGridLayoutMetrics, SolidGridVisibleRange, SolidGridState
- Key fns: solid_grid_cell_ex, solid_grid_cell, default_solid_grid_cells, solid_grid_new, set_solid_grid_env, set_solid_grid_variant, set_solid_grid_orientation, set_solid_grid_sizing_mode, set_solid_grid_selection_mode, set_solid_grid_tint

## solid_menu_bar.blood (1119 lines)
- Structs: SolidMenuBarEntry, SolidMenuBarStatusItem, SolidMenuBarState
- Key fns: solid_menu_bar_entry, solid_menu_bar_status_item, solid_menu_bar_new, set_solid_menu_bar_env, set_solid_menu_bar_variant, set_solid_menu_bar_tint, set_solid_menu_bar_rtl, set_solid_menu_bar_show_background, reposition_solid_menu_bar, solid_menu_bar_bounds

## solid_navigation_stack.blood (1545 lines)
- Structs: SolidNavRouteEntry, SolidNavToolbarAction, SolidNavigationStackState
- Key fns: solid_nav_route_ex, solid_nav_route, solid_nav_toolbar_action, solid_nav_stack_new, set_solid_nav_stack_env, set_solid_nav_stack_variant, set_solid_nav_stack_tint, set_solid_nav_stack_rtl, set_solid_nav_stack_window_active, set_solid_nav_stack_disabled

## solid_page_control.blood (857 lines)
- Structs: SolidPageControlState
- Key fns: solid_page_control_new, set_solid_page_control_env, set_solid_page_control_variant, set_solid_page_control_tint, set_solid_page_control_window_active, set_solid_page_control_rtl, set_solid_page_count, set_solid_current_page, set_solid_page_progress, set_solid_page_auto_advance

## solid_picker.blood (1182 lines)
- Structs: SolidPickerOption, SolidPickerState
- Key fns: solid_picker_option_ex, solid_picker_option, solid_picker_new, set_solid_picker_env, set_solid_picker_variant, set_solid_picker_tint, set_solid_picker_rtl, set_solid_picker_window_active, set_solid_picker_style, set_solid_picker_disabled

## solid_popover.blood (1260 lines)
- Structs: SolidPopoverAction, SolidPopoverState
- Key fns: solid_popover_action, solid_popover_new, set_solid_popover_env, set_solid_popover_variant, set_solid_popover_tint, set_solid_popover_rtl, set_solid_popover_window_active, set_solid_popover_disabled, set_solid_popover_anchor, set_solid_popover_content

## solid_progress.blood (891 lines)
- Structs: SolidProgressState
- Key fns: solid_progress_format_percent, solid_progress_tier_thickness, solid_progress_tier_circular_diameter, solid_progress_normalized, effective_solid_progress_bounds, solid_progress_hit_bounds, solid_progress_hit_test, solid_progress_spinner_tick_changed, is_solid_progress_animating, solid_progress_needs_redraw

## solid_scroll_view.blood (774 lines)
- Structs: SolidScrollViewState
- Key fns: solid_scroll_view_new, solid_scroll_max_x, solid_scroll_max_y, solid_rubber_band_offset, solid_scroll_to_offset, solid_scroll_ensure_visible, solid_scroll_v_thumb_rect, solid_scroll_h_thumb_rect, solid_scroll_view_bounds, solid_scroll_view_is_animating

## solid_searchfield.blood (1048 lines)
- Structs: SolidSearchFieldState
- Key fns: effective_solid_searchfield_widths, effective_solid_searchfield_height, solid_searchfield_preset_height, solid_searchfield_new, reposition_solid_searchfield, set_solid_searchfield_variant, set_solid_searchfield_tint, set_solid_searchfield_size_preset, is_solid_searchfield_animating, solid_popover_rect

## solid_settings_window.blood (1669 lines)
- Structs: SolidSettingsPane, SolidSettingsRow, SolidSettingsWindowState
- Key fns: solid_settings_pane, solid_settings_row_toggle, solid_settings_row_slider, solid_settings_row_picker, solid_settings_row_button, solid_settings_target_height, solid_settings_window_new, present_solid_settings_window, dismiss_solid_settings_window, select_solid_settings_pane

## solid_sheet.blood (1652 lines)
- Structs: SolidSheetAction, SolidSheetState
- Key fns: solid_sheet_action, solid_sheet_detent_fraction, solid_sheet_new, set_solid_sheet_env, set_solid_sheet_variant, set_solid_sheet_tint, set_solid_sheet_window_active, set_solid_sheet_rtl, set_solid_sheet_content, add_solid_sheet_action

## solid_skeleton.blood (591 lines)
- Structs: SolidSkeletonState
- Key fns: solid_skeleton_preset_name, solid_skeleton_new, set_solid_skeleton_env, set_solid_skeleton_variant, set_solid_skeleton_window_active, enable_solid_skeleton_custom_tint, clear_solid_skeleton_custom_tint, set_solid_skeleton_layout_direction, set_solid_skeleton_preset, set_solid_skeleton_shimmer_style

## solid_stepper.blood (1308 lines)
- Structs: SolidStepperState
- Key fns: solid_stepper_dimensions_for_size, solid_stepper_segment_width, solid_stepper_minus_hit_rect, solid_stepper_plus_hit_rect, solid_stepper_hit_rect, solid_stepper_damage_rect, format_solid_stepper_value, solid_stepper_new, reposition_solid_stepper, solid_stepper_set_size

## solid_surface_card.blood (664 lines)
- Structs: SolidSurfaceCardState
- Key fns: solid_surface_card_new, set_solid_surface_card_env, set_solid_surface_card_variant, set_solid_surface_card_window_active, set_solid_surface_card_rtl, solid_surface_card_action_rect, solid_surface_card_hit_test, solid_surface_card_bounds, solid_surface_card_is_animating, solid_surface_card_damage_rect

## solid_tabbar.blood (1663 lines)
- Structs: SolidTabItem, SolidTabBarState
- Key fns: solid_tabbar_height_for_size, solid_tabbar_visual_slot, effective_solid_tabbar_size, solid_tabbar_layout_metrics, solid_tabbar_hit_rect, solid_tabbar_damage_rect, solid_tabbar_appearance_env, solid_tabbar_set_appearance_env, solid_tabbar_set_backdrop_luma, solid_tabbar_set_variant

## solid_text_editor.blood (927 lines)
- Structs: SolidTextEditorState
- Key fns: solid_text_editor_new, ste_has_selection, ste_selection_bounds, ste_selected_text, ste_undo, ste_redo, ste_delete_selection, ste_insert_str, ste_backspace, ste_delete_forward

## solid_textfield.blood (1852 lines)
- Structs: SolidTextFieldState
- Key fns: effective_solid_textfield_size, solid_textfield_preset_height, solid_textfield_text_scale, solid_textfield_corner_radius, solid_textfield_bullet_step, solid_textfield_bullet_diameter, solid_textfield_is_masked, solid_ascii_codepoint_to_str, solid_sanitize_single_line_text, solid_find_prev_word_boundary

## solid_title_bar.blood (1256 lines)
- Structs: SolidTitleBarAction, SolidTitleBarState
- Key fns: solid_title_bar_action, solid_title_bar_target_height, solid_title_bar_new, set_solid_title_bar_env, set_solid_title_bar_variant, set_solid_title_bar_tint, set_solid_title_bar_rtl, set_solid_title_bar_scroll_edge, set_solid_title_bar_style, set_solid_title_bar_window_active

## solid_toast.blood (990 lines)
- Structs: SolidToastState
- Key fns: solid_toast_tone_name, solid_toast_placement_name, solid_toast_new, set_solid_toast_env, set_solid_toast_variant, set_solid_toast_window_active, enable_solid_toast_custom_tint, clear_solid_toast_custom_tint, set_solid_toast_layout_direction, set_solid_toast_tone

## solid_tooltip.blood (936 lines)
- Structs: SolidTooltipState
- Key fns: solid_tooltip_new, set_solid_tooltip_env, set_solid_tooltip_variant, set_solid_tooltip_tint, set_solid_tooltip_rtl, set_solid_tooltip_window_active, set_solid_tooltip_disabled, set_solid_tooltip_anchor, set_solid_tooltip_text, show_solid_tooltip_now

## surface_card.blood (718 lines)
- Structs: ImageViewState, SurfaceCardState
- Key fns: image_view_new, image_resolve_radius, image_content_rect, image_set_phase, image_is_animating, update_image_view, draw_image_view, image_a11y_role, image_a11y_value, surface_card_new

## text_editor.blood (937 lines)
- Structs: TextEditorState
- Key fns: sanitize_multiline_text, text_editor_new, split_hard_lines, line_count, offset_to_line_col, line_start_offset, line_end_offset, line_col_to_offset, te_has_selection, te_selection_bounds

## title_bar.blood (975 lines)
- Structs: TitleBarAction, TitleBarState
- Key fns: title_bar_action, title_bar_target_height, title_bar_new, set_title_bar_env, set_title_bar_group, set_title_bar_material, set_title_bar_tint, set_title_bar_rtl, set_title_bar_scroll_edge, set_title_bar_style

## toast.blood (842 lines)
- Structs: ToastState
- Key fns: toast_tone_name, toast_placement_name, toast_new, set_toast_env, set_toast_group, set_toast_material, enable_toast_custom_tint, clear_toast_custom_tint, set_toast_layout_direction, set_toast_tone

## tokens.blood (566 lines)
- Structs: ColorRGBA, ShadowToken, DesignTokenSet
- Key fns: rgba, default_token_set, token_set_from_config, dynamic_type_scale, dynamic_type_name, is_accessibility_type_size, spacing_px, resolve_corner_radius, concentric_radius, control_height_px

## toolbar.blood (1223 lines)
- Structs: ToolbarItem, ToolbarState
- Key fns: toolbar_shortcut_matches, toolbar_item, toolbar_item_width_for, toolbar_item_width, compute_visible_count_with_detach, compute_visible_count_for, compute_visible_count, toolbar_new, set_toolbar_env, set_toolbar_group

## typography.blood (788 lines)
- Structs: TextMetrics, TextStyleSpec, IconSpec
- Key fns: default_text_style_spec, text_style_name, text_style_base_pt, text_style_default_weight, resolve_text_metrics, truncate_text_mode, wrap_text_lines, measure_text_block, draw_styled_text, icon_size_preset_px
