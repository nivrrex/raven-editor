/*
 * ui.c - main window: menu bar, tab view, status bar, Go to line dialog.
 */
#include "ui.h"
#include "app_icon.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
#else
#include <windows.h>
#endif

static Rid ui_menu_item(App* app, Rid menu, const char* text, const char* action, int checkable, int checked) {
	Rid item = Rmenu_add_item(menu, text);
	if (item == R_INVALID_ID) return item;
	Rwidget_set_action(item, action);
	app_register_menu_item(app, action, item);
	if (checkable) {
		Rmenu_item_set_checkable(item, 1);
		Rmenu_item_set_checked(item, checked ? 1 : 0);
	}
	return item;
}

static void ui_goto_go(Rid button, void* user_data) {
	App* app = (App*)user_data;
	Document* doc;
	int line;
	(void)button;
	if (!app) return;
	doc = app_active_doc(app);
	if (app->goto_input != R_INVALID_ID && Rwidget_is_valid(app->goto_input)) {
		char* end = NULL;
		long parsed = strtol(Rtext_input_get_text(app->goto_input), &end, 10);
		if (parsed < 0) line = 0;
		else if (parsed > 2147483647L) line = 2147483647;
		else line = (int)parsed;
		if (doc && line > 0) app_goto_line(app, doc, line);
		Rdialog_close(app->goto_input, 1);
	}
}

static void ui_goto_cancel(Rid button, void* user_data) {
	App* app = (App*)user_data;
	(void)button;
	if (!app) return;
	if (app->goto_input != R_INVALID_ID && Rwidget_is_valid(app->goto_input)) Rdialog_close(app->goto_input, 0);
}

static void ui_goto_closed(Rid content, int result, void* user_data) {
	App* app = (App*)user_data;
	Document* doc;
	(void)content;
	(void)result;
	if (!app) return;
	app->goto_input = R_INVALID_ID;
	doc = app_active_doc(app);
	if (doc && !app->headless && doc->editor != R_INVALID_ID && Rwidget_is_valid(doc->editor)) Rwidget_focus(doc->editor);
}

void ui_open_goto_dialog(App* app) {
	Rid border, box, input, row, go, cancel;
	if (!app || app->window == R_INVALID_ID || app->headless) return;
	if (Rwindow_has_dialog(app->window)) return;
	border = Rwidget_create(R_WIDGET_BORDER);
	Rborder_set_padding(border, 16, 16, 16, 16);
	box = Rwidget_create(R_WIDGET_VBOX);
	Rpanel_set_spacing(box, 10);
	Rwidget_add_child(border, box);

	Rwidget_add_child(box, Rlabel_create(i18n_get(app->lang, STR_GOTO_LABEL)));
	input = Rwidget_create(R_WIDGET_TEXT_INPUT);
	Rwidget_set_name(input, "goto.input");
	Rwidget_set_size(input, 240, 30);
	Rwidget_add_child(box, input);
	app->goto_input = input;

	row = Rwidget_create(R_WIDGET_HBOX);
	Rpanel_set_spacing(row, 8);
	Rwidget_add_child(box, row);
	cancel = Rbutton_create(i18n_get(app->lang, STR_CANCEL));
	Rbutton_set_clicked_callback(cancel, ui_goto_cancel, app);
	Rslot_set_halign(cancel, R_HALIGN_RIGHT);
	Rwidget_add_child(row, cancel);
	go = Rbutton_create(i18n_get(app->lang, STR_GO));
	Rbutton_set_clicked_callback(go, ui_goto_go, app);
	Rwidget_add_child(row, go);

	Rdialog_open(app->window, border, ui_goto_closed, app);
	Rwidget_focus(input);
}

void ui_sync_view_menu(App* app) {
	if (!app) return;
	if (app->menu_line_numbers != R_INVALID_ID && Rwidget_is_valid(app->menu_line_numbers))
		Rmenu_item_set_checked(app->menu_line_numbers, app->show_line_numbers);
	if (app->menu_word_wrap != R_INVALID_ID && Rwidget_is_valid(app->menu_word_wrap))
		Rmenu_item_set_checked(app->menu_word_wrap, app->word_wrap);
	if (app->menu_eol != R_INVALID_ID && Rwidget_is_valid(app->menu_eol))
		Rmenu_item_set_checked(app->menu_eol, app->show_eol);
}

static Rid ui_context_item(App* app, int slot, const char* text, const char* action, const char* name) {
	Rid item = Rmenu_add_item(app->context_menu, text);
	if (item == R_INVALID_ID) return item;
	Rwidget_set_name(item, name);
	Rwidget_set_action(item, action);
	if (slot >= 0 && slot < 8) app->context_items[slot] = item;
	return item;
}

Rid ui_build(App* app) {
	Rid window, root, menu, tab_view, content_slot, status_box, status, position, eol, language;
	if (!app) return R_INVALID_ID;
	{
		int ww = app->settings.window_width;
		int wh = app->settings.window_height;
		if (ww < 400) ww = 400;
		if (ww > 7680) ww = 7680;
		if (wh < 300) wh = 300;
		if (wh > 4320) wh = 4320;
		window = Rwindow_create(i18n_get(app->lang, STR_APP_TITLE), ww, wh, R_WINDOW_DEFAULT);
	}
	if (window == R_INVALID_ID) return R_INVALID_ID;
	app->window = window;
	Rwindow_set_min_size(window, 400, 300);
	Rwindow_set_icon(window, g_app_icon_rgba, APP_ICON_WIDTH, APP_ICON_HEIGHT);

	root = Rwidget_create(R_WIDGET_VBOX);
	Rwindow_set_content(window, root);

	/* ---- menu bar ---- */
	app->menubar = Rwidget_create(R_WIDGET_MENU_BAR);
	Rwidget_set_name(app->menubar, "menubar");
	Rwidget_add_child(root, app->menubar);

	menu = Rmenu_add_menu(app->menubar, i18n_get(app->lang, STR_MENU_FILE));
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_NEW), "file.new", 0, 0);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_OPEN), "file.open", 0, 0);
	Rmenu_add_separator(menu);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_SAVE), "file.save", 0, 0);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_SAVE_AS), "file.save_as", 0, 0);
	Rmenu_add_separator(menu);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_CLOSE_TAB), "file.close", 0, 0);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_QUIT), "file.quit", 0, 0);

	menu = Rmenu_add_menu(app->menubar, i18n_get(app->lang, STR_MENU_EDIT));
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_UNDO), "edit.undo", 0, 0);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_REDO), "edit.redo", 0, 0);
	Rmenu_add_separator(menu);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_CUT), "edit.cut", 0, 0);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_COPY), "edit.copy", 0, 0);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_PASTE), "edit.paste", 0, 0);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_SELECT_ALL), "edit.select_all", 0, 0);
	Rmenu_add_separator(menu);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_FIND), "edit.find", 0, 0);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_REPLACE), "edit.replace", 0, 0);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_GOTO_LINE), "edit.goto_line", 0, 0);
	Rmenu_add_separator(menu);
	Rmenu_add_separator(menu);
	{
		/* Line actions live in a sub-menu: the Edit menu stays short enough
		 * for a 150%+ DPI screen (menus do not scroll). */
		Rid line_menu = Rmenu_add_menu(menu, i18n_get(app->lang, STR_MENU_LINE_ACTIONS));
		ui_menu_item(app, line_menu, i18n_get(app->lang, STR_MENU_DELETE_LINE), "line.delete", 0, 0);
		ui_menu_item(app, line_menu, i18n_get(app->lang, STR_MENU_DUPLICATE_LINE), "line.duplicate", 0, 0);
		ui_menu_item(app, line_menu, i18n_get(app->lang, STR_MENU_MOVE_LINE_UP), "line.move_up", 0, 0);
		ui_menu_item(app, line_menu, i18n_get(app->lang, STR_MENU_MOVE_LINE_DOWN), "line.move_down", 0, 0);
		ui_menu_item(app, line_menu, i18n_get(app->lang, STR_MENU_DELETE_TO_EOL), "line.delete_to_eol", 0, 0);
		ui_menu_item(app, line_menu, i18n_get(app->lang, STR_MENU_DELETE_TO_BOL), "line.delete_to_bol", 0, 0);
		ui_menu_item(app, line_menu, i18n_get(app->lang, STR_MENU_TOGGLE_COMMENT), "line.toggle_comment", 0, 0);
	}

	menu = Rmenu_add_menu(app->menubar, i18n_get(app->lang, STR_MENU_TOOLS));
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_FIND_IN_FILES), "edit.find_files", 0, 0);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_SETTINGS), "app.settings", 0, 0);

	menu = Rmenu_add_menu(app->menubar, i18n_get(app->lang, STR_MENU_VIEW));
	app->menu_line_numbers = ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_LINE_NUMBERS), "view.line_numbers", 1, app->show_line_numbers);
	app->menu_word_wrap = ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_WORD_WRAP), "view.word_wrap", 1, app->word_wrap);
	app->menu_eol = ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_SHOW_EOL), "view.eol", 1, app->show_eol);
	Rmenu_add_separator(menu);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_NEXT_TAB), "view.next_tab", 0, 0);
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_PREV_TAB), "view.prev_tab", 0, 0);

	menu = Rmenu_add_menu(app->menubar, i18n_get(app->lang, STR_MENU_HELP));
	ui_menu_item(app, menu, i18n_get(app->lang, STR_MENU_ABOUT), "help.about", 0, 0);

	/* ---- document area: tabs or single-window host ---- */
	content_slot = Rwidget_create(R_WIDGET_VBOX);
	app->content_slot = content_slot;
	Rwidget_set_name(content_slot, "content");
	Rslot_set_fill(content_slot, 1.0f);
	Rwidget_add_child(root, content_slot);
	if (app->window_mode == WINDOW_MODE_SINGLE) {
		app->single_host = Rwidget_create(R_WIDGET_VBOX);
		app->tab_view = R_INVALID_ID;
		Rwidget_set_name(app->single_host, "single");
		Rslot_set_fill(app->single_host, 1.0f);
		Rwidget_add_child(content_slot, app->single_host);
	} else {
		app->single_host = R_INVALID_ID;
		tab_view = Rwidget_create(R_WIDGET_TAB_VIEW);
		app->tab_view = tab_view;
		Rwidget_set_name(tab_view, "tabs");
		Rslot_set_fill(tab_view, 1.0f);
		Rwidget_add_child(content_slot, tab_view);
		Rtab_view_set_documents(tab_view, 1);
		Rtab_view_set_changed_callback(tab_view, app_on_tab_changed, app);
		Rtab_view_set_close_callback(tab_view, app_on_tab_close, app);
	}

	/* ---- status bar ---- */
	status_box = Rwidget_create(R_WIDGET_HBOX);
	Rpanel_set_spacing(status_box, 16);
	Rslot_set_padding(status_box, 10, 4, 10, 4);
	Rwidget_add_child(root, status_box);
	status = Rlabel_create("");
	app->status = status;
	Rwidget_set_name(status, "status");
	Rslot_set_fill(status, 1.0f);
	Rwidget_add_child(status_box, status);
	language = Rlabel_create("");
	app->language_label = language;
	Rwidget_set_name(language, "status.language");
	Rwidget_add_child(status_box, language);
	{
		Rid encoding = Rlabel_create("");
		app->encoding_label = encoding;
		Rwidget_set_name(encoding, "status.encoding");
		Rwidget_add_child(status_box, encoding);
	}
	eol = Rlabel_create("");
	app->eol_label = eol;
	Rwidget_set_name(eol, "status.eol");
	Rwidget_add_child(status_box, eol);
	position = Rlabel_create("");
	app->position_label = position;
	Rwidget_set_name(position, "status.position");
	Rwidget_add_child(status_box, position);

	/* ---- editor context menu (right click) ---- */
	app->context_menu = Rwidget_create(R_WIDGET_MENU);
	Rwidget_set_name(app->context_menu, "context.edit");
	ui_context_item(app, 0, i18n_get(app->lang, STR_MENU_UNDO), "edit.undo", "context.undo");
	ui_context_item(app, 1, i18n_get(app->lang, STR_MENU_REDO), "edit.redo", "context.redo");
	Rmenu_add_separator(app->context_menu);
	ui_context_item(app, 2, i18n_get(app->lang, STR_MENU_CUT), "edit.cut", "context.cut");
	ui_context_item(app, 3, i18n_get(app->lang, STR_MENU_COPY), "edit.copy", "context.copy");
	ui_context_item(app, 4, i18n_get(app->lang, STR_MENU_PASTE), "edit.paste", "context.paste");
	ui_context_item(app, 5, i18n_get(app->lang, STR_MENU_SELECT_ALL), "edit.select_all", "context.select_all");
	Rmenu_add_separator(app->context_menu);
	ui_context_item(app, 6, i18n_get(app->lang, STR_MENU_FIND), "edit.find", "context.find");
	ui_context_item(app, 7, i18n_get(app->lang, STR_MENU_REPLACE), "edit.replace", "context.replace");

	Rwindow_set_close_callback(window, app_on_window_close, app);
	Rwindow_set_resize_callback(window, app_on_window_resize, app);
	Rwindow_set_drop_callback(window, app_on_drop, app);
	Rset_frame_callback(app_on_frame, app);
	app_apply_keymap(app);
	return window;
}

/* ---------------------------------------------------------------------------
 *  Settings dialog (stage 6)
 * ------------------------------------------------------------------------- */

typedef struct SettingsUi {
	App* app;
	Rid root;
	Rid status_label;
	Rid language, theme, encoding;
	Rid window_mode, renderer, remember_window_size, window_width, window_height;
	Rid font_family, font_size, ui_scale;
	Rid indent_width, indent_type, tab_width, auto_indent, word_wrap, line_numbers;
	Rid indent_guides, show_eol, column_pad_short;
	Rid mmap_threshold, mimalloc, stringzilla;
	Rid shortcut_buttons[KEYMAP_MAX_ACTIONS];
	int capture_index;
	int updating;
} SettingsUi;

static void settings_set_message(SettingsUi* ui, const char* text) {
	if (!ui || ui->status_label == R_INVALID_ID || !Rwidget_is_valid(ui->status_label)) return;
	Rlabel_set_text(ui->status_label, text ? text : "");
}

static void settings_refresh_shortcut_buttons(SettingsUi* ui) {
	int i, count = keymap_action_count();
	if (!ui) return;
	for (i = 0; i < count; i++) {
		char text[64];
		Rid button = ui->shortcut_buttons[i];
		if (button == R_INVALID_ID || !Rwidget_is_valid(button)) continue;
		keymap_chord_to_string(keymap_chord_for(&ui->app->keymap, keymap_action_id(i)), text, sizeof(text));
		Rbutton_set_text(button, text);
	}
}

static void settings_sync_controls(SettingsUi* ui) {
	Settings* s;
	if (!ui) return;
	s = &ui->app->settings;
	ui->updating = 1;
	Rcombo_box_set_selected(ui->language, s->language);
	Rcombo_box_set_selected(ui->theme, s->theme >= 0 && s->theme <= 2 ? s->theme : 0);
	Rcombo_box_set_selected(ui->window_mode, s->window_mode == 1 ? 1 : 0);
	Rcombo_box_set_selected(ui->renderer, s->renderer == 1 ? 1 : 0);
	Rcheckbox_set_checked(ui->remember_window_size, s->remember_window_size);
	Rspin_box_set_value(ui->window_width, s->window_width);
	Rspin_box_set_value(ui->window_height, s->window_height);
	{
		static const int scales[6] = { 0, 100, 125, 150, 175, 200 };
		int selected = 0, k;
		for (k = 0; k < 6; k++) if (s->ui_scale == scales[k]) selected = k;
		Rcombo_box_set_selected(ui->ui_scale, selected);
	}
	Rcombo_box_set_selected(ui->encoding, s->encoding);
	{
		int selected = 0, count = Rcombo_box_get_item_count(ui->font_family), i;
		if (s->font_family[0]) {
			for (i = 0; i < count; i++) {
				const char* item = Rcombo_box_get_item_text(ui->font_family, i);
				if (item && strcmp(item, s->font_family) == 0) { selected = i; break; }
			}
			if (i == count) {
				if (strcmp(s->font_family, "Monospace") == 0) selected = 1;
				else if (strcmp(s->font_family, "Roboto") == 0) selected = 2;
				else { Rcombo_box_set_text(ui->font_family, s->font_family); selected = -1; }
			}
		}
		if (selected >= 0) Rcombo_box_set_selected(ui->font_family, selected);
	}
	Rspin_box_set_value(ui->indent_width, s->indent_width);
	Rspin_box_set_value(ui->font_size, s->font_size);
	Rcombo_box_set_selected(ui->indent_type, s->indent_type);
	Rspin_box_set_value(ui->tab_width, s->tab_width);
	Rcheckbox_set_checked(ui->auto_indent, s->auto_indent);
	Rcheckbox_set_checked(ui->word_wrap, s->word_wrap);
	Rcheckbox_set_checked(ui->line_numbers, s->line_numbers);
	Rcheckbox_set_checked(ui->indent_guides, s->indent_guides);
	Rcheckbox_set_checked(ui->show_eol, s->show_eol);
	Rcheckbox_set_checked(ui->column_pad_short, s->column_pad_short);
	Rspin_box_set_value(ui->mmap_threshold, s->mmap_threshold_mb);
	Rcheckbox_set_checked(ui->mimalloc, s->enable_mimalloc);
	Rcheckbox_set_checked(ui->stringzilla, s->enable_stringzilla);
	ui->updating = 0;
	settings_refresh_shortcut_buttons(ui);
}

static void settings_commit(SettingsUi* ui) {
	App* app;
	if (!ui || !ui->app) return;
	app = ui->app;
	app->settings.keymap = app->keymap;
	app_apply_settings(app);
	if (!settings_save(&app->settings)) {
		settings_set_message(ui, i18n_get(app->lang, STR_CANNOT_WRITE_CONFIG));
	} else {
		char msg[300];
		app->window_size_dirty = 0;
		char path[256];
		if (settings_config_path(path, sizeof(path)))
			snprintf(msg, sizeof(msg), i18n_get(app->lang, STR_SAVED_TO_FMT), path);
		else snprintf(msg, sizeof(msg), "%s", i18n_get(app->lang, STR_SAVED));
		settings_set_message(ui, msg);
	}
}

static void settings_spin_changed(Rid spin, double value, void* user_data) {
	SettingsUi* ui = (SettingsUi*)user_data;
	Settings* s;
	if (!ui || ui->updating) return;
	s = &ui->app->settings;
	if (spin == ui->font_size) s->font_size = (int)(value + 0.5);
	else if (spin == ui->indent_width) s->indent_width = (int)(value + 0.5);
	else if (spin == ui->tab_width) s->tab_width = (int)(value + 0.5);
	else if (spin == ui->mmap_threshold) s->mmap_threshold_mb = (int)(value + 0.5);
	else if (spin == ui->window_width) s->window_width = (int)(value + 0.5);
	else if (spin == ui->window_height) s->window_height = (int)(value + 0.5);
	settings_commit(ui);
}

static void settings_check_changed(Rid check, int checked, void* user_data) {
	SettingsUi* ui = (SettingsUi*)user_data;
	Settings* s;
	if (!ui || ui->updating) return;
	s = &ui->app->settings;
	if (check == ui->auto_indent) s->auto_indent = checked ? 1 : 0;
	else if (check == ui->word_wrap) s->word_wrap = checked ? 1 : 0;
	else if (check == ui->line_numbers) s->line_numbers = checked ? 1 : 0;
	else if (check == ui->indent_guides) s->indent_guides = checked ? 1 : 0;
	else if (check == ui->show_eol) s->show_eol = checked ? 1 : 0;
	else if (check == ui->column_pad_short) s->column_pad_short = checked ? 1 : 0;
	else if (check == ui->mimalloc) s->enable_mimalloc = checked ? 1 : 0;
	else if (check == ui->stringzilla) s->enable_stringzilla = checked ? 1 : 0;
	else if (check == ui->remember_window_size) {
		s->remember_window_size = checked ? 1 : 0;
		if (checked && !ui->app->headless && ui->app->window != R_INVALID_ID && Rwindow_is_valid(ui->app->window)) {
			int w = 0, h = 0;
			Rwindow_get_size(ui->app->window, &w, &h);
			if (w > 0 && h > 0) {
				if (w < 400) w = 400;
				if (w > 7680) w = 7680;
				if (h < 300) h = 300;
				if (h > 4320) h = 4320;
				s->window_width = w;
				s->window_height = h;
				ui->app->applied_window_width = w;
				ui->app->applied_window_height = h;
			}
		}
		settings_commit(ui);
		settings_sync_controls(ui);
		return;
	}
	settings_commit(ui);
}

static void settings_combo_changed(Rid combo, int index, void* user_data) {
	SettingsUi* ui = (SettingsUi*)user_data;
	if (!ui || ui->updating) return;
	if (combo == ui->indent_type) {
		ui->app->settings.indent_type = index == 1 ? 1 : 0;
	} else if (combo == ui->language) {
		ui->app->settings.language = index;
	} else if (combo == ui->theme) {
		ui->app->settings.theme = index < 0 ? 0 : (index > 2 ? 2 : index);
	} else if (combo == ui->window_mode) {
		ui->app->settings.window_mode = index == 1 ? 1 : 0;
	} else if (combo == ui->renderer) {
		ui->app->settings.renderer = index == 1 ? 1 : 0;
	} else if (combo == ui->ui_scale) {
		static const int scales[6] = { 0, 100, 125, 150, 175, 200 };
		ui->app->settings.ui_scale = (index >= 0 && index < 6) ? scales[index] : 0;
	} else if (combo == ui->encoding) {
		ui->app->settings.encoding = index;
	} else {
		return;
	}
	settings_commit(ui);
	if (combo == ui->window_mode && ui->app->settings.window_mode != ui->app->window_mode) {
		settings_sync_controls(ui);
		settings_set_message(ui, i18n_get(ui->app->lang, STR_MODE_SINGLE_NEED_SAVE));
	} else if (combo == ui->language) {
		settings_set_message(ui, i18n_get(ui->app->lang, STR_LANGUAGE_SAVED_RESTART));
	} else if (combo == ui->renderer) {
		settings_set_message(ui, i18n_get(ui->app->lang, STR_RENDERER_SAVED_RESTART));
	}
}

static const char* settings_font_from_combo(SettingsUi* ui, const char* text, int index) {
	const char* label;
	if (index >= 0) {
		label = Rcombo_box_get_item_text(ui->font_family, index);
		if (label) text = label;
	}
	if (!text) return "";
	if (strcmp(text, i18n_get(ui->app->lang, STR_FONT_DEFAULT)) == 0) return "";
	if (strcmp(text, i18n_get(ui->app->lang, STR_FONT_MONOSPACE)) == 0) return "Monospace";
	if (strcmp(text, i18n_get(ui->app->lang, STR_FONT_ROBOTO)) == 0) return "Roboto";
	return text;
}

static void settings_font_changed(Rid combo, int index, void* user_data) {
	SettingsUi* ui = (SettingsUi*)user_data;
	const char* family;
	if (!ui || ui->updating) return;
	family = settings_font_from_combo(ui, Rcombo_box_get_text(combo), index);
	snprintf(ui->app->settings.font_family, sizeof(ui->app->settings.font_family), "%s", family);
	settings_commit(ui);
	if (ui->app->font_load_failed)
		settings_set_message(ui, i18n_get(ui->app->lang, STR_FONT_LOAD_FAILED_FMT));
}

static void settings_font_text_changed(Rid combo, const char* text, void* user_data) {
	SettingsUi* ui = (SettingsUi*)user_data;
	const char* family;
	(void)combo;
	if (!ui || ui->updating) return;
	family = settings_font_from_combo(ui, text, -1);
	if (strcmp(family, ui->app->settings.font_family) == 0) return;
	snprintf(ui->app->settings.font_family, sizeof(ui->app->settings.font_family), "%s", family);
	settings_commit(ui);
	if (ui->app->font_load_failed)
		settings_set_message(ui, i18n_get(ui->app->lang, STR_FONT_LOAD_FAILED_FMT));
}

static void settings_shortcut_button(Rid button, void* user_data) {
	SettingsUi* ui = (SettingsUi*)user_data;
	int i, count;
	if (!ui) return;
	count = keymap_action_count();
	for (i = 0; i < count; i++) {
		if (ui->shortcut_buttons[i] == button) {
			settings_refresh_shortcut_buttons(ui);
			ui->capture_index = i;
			Rbutton_set_text(button, i18n_get(ui->app->lang, STR_PRESS_KEYS));
			settings_set_message(ui, i18n_get(ui->app->lang, STR_PRESS_NEW_SHORTCUT));
			if (ui->root != R_INVALID_ID && Rwidget_is_valid(ui->root)) Rwidget_focus(ui->root);
			return;
		}
	}
}

static void settings_reset_shortcuts(Rid button, void* user_data) {
	SettingsUi* ui = (SettingsUi*)user_data;
	(void)button;
	if (!ui) return;
	app_reset_keymap(ui->app);
	settings_refresh_shortcut_buttons(ui);
	settings_commit(ui);
	settings_set_message(ui, i18n_get(ui->app->lang, STR_SHORTCUTS_RESET));
}

static int settings_root_event(Rid widget, const REvent* event, void* user_data) {
	SettingsUi* ui = (SettingsUi*)user_data;
	RKey key;
	Ruint mods;
	(void)widget;
	if (!ui || ui->capture_index < 0) return R_FALSE;
	if (event->type != R_EVENT_KEY_DOWN) return R_FALSE;
	key = event->key;
	mods = event->modifiers & (Ruint)(R_MOD_SHIFT | R_MOD_CTRL | R_MOD_ALT | R_MOD_SUPER);
	if (key == R_KEY_UNKNOWN || key == R_KEY_LEFT_SHIFT || key == R_KEY_RIGHT_SHIFT || key == R_KEY_LEFT_CTRL || key == R_KEY_RIGHT_CTRL ||
		key == R_KEY_LEFT_ALT || key == R_KEY_RIGHT_ALT || key == R_KEY_LEFT_SUPER || key == R_KEY_RIGHT_SUPER) return R_TRUE;
	if (key == R_KEY_ESCAPE && mods == 0) {
		ui->capture_index = -1;
		settings_refresh_shortcut_buttons(ui);
		settings_set_message(ui, i18n_get(ui->app->lang, STR_REBIND_CANCELLED));
		return R_TRUE;
	}
	{
		int index = ui->capture_index;
		const char* action_id = keymap_action_id(index);
		char chord_text[64], detail[160], msg[256];
		KeyChord chord;
		chord.key = key;
		chord.mods = mods;
		keymap_chord_to_string(chord, chord_text, sizeof(chord_text));
		if (app_rebind_action(ui->app, action_id, chord_text, detail, sizeof(detail)) == KEYMAP_OK) {
			snprintf(msg, sizeof(msg), i18n_get(ui->app->lang, STR_BOUND_TO_FMT), action_id, chord_text);
			settings_set_message(ui, msg);
		} else {
			snprintf(msg, sizeof(msg), "%s", detail[0] ? detail : i18n_get(ui->app->lang, STR_CANNOT_BIND));
			settings_set_message(ui, msg);
		}
		ui->capture_index = -1;
		settings_refresh_shortcut_buttons(ui);
		settings_save(&ui->app->settings);
	}
	return R_TRUE;
}

static void settings_close(Rid button, void* user_data) {
	SettingsUi* ui = (SettingsUi*)user_data;
	(void)button;
	if (!ui) return;
	if (ui->root != R_INVALID_ID && Rwidget_is_valid(ui->root)) Rdialog_close(ui->root, 1);
}

static void settings_dialog_closed(Rid content, int result, void* user_data) {
	SettingsUi* ui = (SettingsUi*)user_data;
	Document* doc;
	(void)content;
	(void)result;
	if (!ui) return;
	if (ui->app->settings_dialog == content) ui->app->settings_dialog = R_INVALID_ID;
	doc = app_active_doc(ui->app);
	if (doc && !ui->app->headless && doc->editor != R_INVALID_ID && Rwidget_is_valid(doc->editor)) Rwidget_focus(doc->editor);
	free(ui);
}

static Rid settings_row(Rid parent, const char* label_text) {
	Rid row = Rwidget_create(R_WIDGET_HBOX);
	Rid label = Rlabel_create(label_text);
	Rpanel_set_spacing(row, 10);
	Rwidget_set_name(row, "settings.row");
	Rwidget_set_size(label, 240, -1);
	Rwidget_set_name(label, "settings.label");
	/* keep the label on the same horizontal center line as the taller control beside it */
	Rslot_set_valign(label, R_VALIGN_CENTER);
	Rwidget_add_child(row, label);
	Rwidget_add_child(parent, row);
	return row;
}

static Rid settings_check_row(SettingsUi* ui, Rid parent, const char* label, Rid* out_check) {
	Rid row = settings_row(parent, label);
	Rid check = Rcheckbox_create("");
	Rwidget_add_child(row, check);
	Rcheckbox_set_changed_callback(check, settings_check_changed, ui);
	*out_check = check;
	return check;
}

static Rid settings_spin_row(SettingsUi* ui, Rid parent, const char* label, double min, double max, double step, Rid* out_spin) {
	Rid row = settings_row(parent, label);
	Rid spin = Rwidget_create(R_WIDGET_SPIN_BOX);
	Rspin_box_set_range(spin, min, max);
	Rspin_box_set_step(spin, step);
	Rspin_box_set_decimals(spin, 0);
	Rspin_box_set_buttons(spin, 1);
	Rspin_box_set_changed_callback(spin, settings_spin_changed, ui);
	Rwidget_add_child(row, spin);
	*out_spin = spin;
	return spin;
}

#ifdef _WIN32
typedef struct UiFontEnum {
	SettingsUi* ui;
	int added;
} UiFontEnum;

static int CALLBACK ui_font_enum_proc(const LOGFONTW* lf, const TEXTMETRICW* tm, DWORD type, LPARAM lparam) {
	UiFontEnum* ctx = (UiFontEnum*)lparam;
	char utf8[256];
	int n, i, count;
	(void)tm;
	/* only scalable TrueType/OpenType fonts (raster fonts cannot be loaded by the editor) */
	if (!(type & TRUETYPE_FONTTYPE)) return 1;
	if (!lf || !lf->lfFaceName[0] || lf->lfFaceName[0] == '@') return 1;
	n = WideCharToMultiByte(CP_UTF8, 0, lf->lfFaceName, -1, utf8, (int)sizeof(utf8), NULL, NULL);
	if (n <= 1) return 1;
	count = Rcombo_box_get_item_count(ctx->ui->font_family);
	for (i = 0; i < count; i++) {
		const char* item = Rcombo_box_get_item_text(ctx->ui->font_family, i);
		if (item && strcmp(item, utf8) == 0) return 1;
	}
	if (ctx->added < 400) {
		Rcombo_box_add_item(ctx->ui->font_family, utf8);
		ctx->added++;
	}
	return 1;
}

static void ui_add_windows_fonts(SettingsUi* ui) {
	HDC dc;
	LOGFONTW lf;
	UiFontEnum ctx;
	if (!ui) return;
	dc = GetDC(NULL);
	if (!dc) return;
	memset(&lf, 0, sizeof(lf));
	lf.lfCharSet = DEFAULT_CHARSET;
	ctx.ui = ui;
	ctx.added = 0;
	EnumFontFamiliesExW(dc, &lf, ui_font_enum_proc, (LPARAM)&ctx, 0);
	ReleaseDC(NULL, dc);
}
#endif

void ui_open_settings_dialog(App* app) {
	SettingsUi* ui;
	Rid border, box, scroll, inner, row, close, reset, label;
	int i, count;
	if (!app || app->window == R_INVALID_ID || app->headless) return;
	if (Rwindow_has_dialog(app->window)) return;
	ui = (SettingsUi*)calloc(1, sizeof(*ui));
	if (!ui) return;
	ui->app = app;
	ui->capture_index = -1;
	for (i = 0; i < KEYMAP_MAX_ACTIONS; i++) ui->shortcut_buttons[i] = R_INVALID_ID;

	border = Rwidget_create(R_WIDGET_BORDER);
	ui->root = border;
	Rborder_set_padding(border, 16, 16, 16, 16);
	Rwidget_set_name(border, "settings.root");
	Rwidget_set_focusable(border, R_TRUE);
	Rwidget_set_event_callback(border, settings_root_event, ui);

	box = Rwidget_create(R_WIDGET_VBOX);
	Rpanel_set_spacing(box, 10);
	Rwidget_add_child(border, box);
	Rwidget_add_child(box, Rlabel_create(i18n_get(app->lang, STR_SETTINGS_TITLE)));

	scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
	Rwidget_set_size(scroll, 620, 430);
	Rslot_set_fill(scroll, 1.0f);
	Rwidget_add_child(box, scroll);
	inner = Rwidget_create(R_WIDGET_VBOX);
	Rpanel_set_spacing(inner, 6);
	Rwidget_add_child(scroll, inner);

	row = settings_row(inner, i18n_get(app->lang, STR_SETTING_LANGUAGE));
	ui->language = Rwidget_create(R_WIDGET_COMBO_BOX);
	Rcombo_box_add_item(ui->language, i18n_get(app->lang, STR_LANG_AUTO));
	Rcombo_box_add_item(ui->language, i18n_get(app->lang, STR_LANG_ZH));
	Rcombo_box_add_item(ui->language, i18n_get(app->lang, STR_LANG_EN));
	Rcombo_box_set_changed_callback(ui->language, settings_combo_changed, ui);
	Rwidget_add_child(row, ui->language);
	row = settings_row(inner, i18n_get(app->lang, STR_SETTING_THEME));
	ui->theme = Rwidget_create(R_WIDGET_COMBO_BOX);
	Rcombo_box_add_item(ui->theme, i18n_get(app->lang, STR_THEME_AUTO));
	Rcombo_box_add_item(ui->theme, i18n_get(app->lang, STR_THEME_LIGHT));
	Rcombo_box_add_item(ui->theme, i18n_get(app->lang, STR_THEME_DARK));
	Rcombo_box_set_changed_callback(ui->theme, settings_combo_changed, ui);
	Rwidget_add_child(row, ui->theme);
	row = settings_row(inner, i18n_get(app->lang, STR_SETTING_WINDOW_MODE));
	ui->window_mode = Rwidget_create(R_WIDGET_COMBO_BOX);
	Rcombo_box_add_item(ui->window_mode, i18n_get(app->lang, STR_MODE_TABS));
	Rcombo_box_add_item(ui->window_mode, i18n_get(app->lang, STR_MODE_SINGLE));
	Rcombo_box_set_changed_callback(ui->window_mode, settings_combo_changed, ui);
	Rwidget_add_child(row, ui->window_mode);
	row = settings_row(inner, i18n_get(app->lang, STR_SETTING_RENDERER));
	ui->renderer = Rwidget_create(R_WIDGET_COMBO_BOX);
	Rcombo_box_add_item(ui->renderer, i18n_get(app->lang, STR_RENDERER_SOFTWARE));
	Rcombo_box_add_item(ui->renderer, i18n_get(app->lang, STR_RENDERER_VULKAN));
	Rcombo_box_set_changed_callback(ui->renderer, settings_combo_changed, ui);
	Rwidget_add_child(row, ui->renderer);
	settings_check_row(ui, inner, i18n_get(app->lang, STR_SETTING_REMEMBER_WINDOW), &ui->remember_window_size);
	settings_spin_row(ui, inner, i18n_get(app->lang, STR_SETTING_WINDOW_WIDTH), 400, 7680, 10, &ui->window_width);
	Rwidget_set_size(ui->window_width, 140, -1);
	settings_spin_row(ui, inner, i18n_get(app->lang, STR_SETTING_WINDOW_HEIGHT), 300, 4320, 10, &ui->window_height);
	Rwidget_set_size(ui->window_height, 140, -1);
	row = settings_row(inner, i18n_get(app->lang, STR_SETTING_FONT));
	ui->font_family = Rwidget_create(R_WIDGET_COMBO_BOX);
	Rcombo_box_add_item(ui->font_family, i18n_get(app->lang, STR_FONT_DEFAULT));
	Rcombo_box_add_item(ui->font_family, i18n_get(app->lang, STR_FONT_MONOSPACE));
	Rcombo_box_add_item(ui->font_family, i18n_get(app->lang, STR_FONT_ROBOTO));
	{
		/* installed font families (Linux: fontconfig, Windows: all GDI families) */
		static const char* const win_families[] = {
			"Consolas", "Courier New", "Lucida Console", "Microsoft YaHei", "SimSun", "SimHei",
			"Segoe UI", "Arial", "Tahoma", "Verdana", "Cascadia Mono", "Cascadia Code", "KaiTi", "FangSong"
		};
		size_t k;
#ifdef _WIN32
		ui_add_windows_fonts(ui);
		if (Rcombo_box_get_item_count(ui->font_family) <= 3) {
			for (k = 0; k < sizeof(win_families) / sizeof(win_families[0]); k++) Rcombo_box_add_item(ui->font_family, win_families[k]);
		}
#else
		FILE* pipe = popen("fc-list --format '%{family[0]}\n' 2>/dev/null | sort -u", "r");
		if (pipe) {
			char line[128];
			int added = 0;
			while (added < 300 && fgets(line, sizeof(line), pipe)) {
				size_t len = strlen(line);
				while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
				if (len == 0) continue;
				Rcombo_box_add_item(ui->font_family, line);
				added++;
			}
			pclose(pipe);
		}
		(void)win_families; (void)k;
#endif
	}
	Rcombo_box_set_editable(ui->font_family, 1);
	Rcombo_box_set_changed_callback(ui->font_family, settings_font_changed, ui);
	Rcombo_box_set_text_changed_callback(ui->font_family, settings_font_text_changed, ui);
	Rwidget_add_child(row, ui->font_family);
	settings_spin_row(ui, inner, i18n_get(app->lang, STR_SETTING_FONT_SIZE), 6, 48, 1, &ui->font_size);
	row = settings_row(inner, i18n_get(app->lang, STR_SETTING_UI_SCALE));
	ui->ui_scale = Rwidget_create(R_WIDGET_COMBO_BOX);
	Rcombo_box_add_item(ui->ui_scale, i18n_get(app->lang, STR_SCALE_AUTO));
	Rcombo_box_add_item(ui->ui_scale, "100%");
	Rcombo_box_add_item(ui->ui_scale, "125%");
	Rcombo_box_add_item(ui->ui_scale, "150%");
	Rcombo_box_add_item(ui->ui_scale, "175%");
	Rcombo_box_add_item(ui->ui_scale, "200%");
	Rcombo_box_set_changed_callback(ui->ui_scale, settings_combo_changed, ui);
	Rwidget_add_child(row, ui->ui_scale);
	row = settings_row(inner, i18n_get(app->lang, STR_SETTING_ENCODING));
	ui->encoding = Rwidget_create(R_WIDGET_COMBO_BOX);
	Rcombo_box_add_item(ui->encoding, i18n_get(app->lang, STR_ENCODING_UTF8));
	Rcombo_box_add_item(ui->encoding, i18n_get(app->lang, STR_ENCODING_GBK));
	Rcombo_box_add_item(ui->encoding, i18n_get(app->lang, STR_ENCODING_ANSI));
	Rcombo_box_set_changed_callback(ui->encoding, settings_combo_changed, ui);
	Rwidget_add_child(row, ui->encoding);

	settings_spin_row(ui, inner, i18n_get(app->lang, STR_SETTING_INDENT_WIDTH), 1, 16, 1, &ui->indent_width);
	row = settings_row(inner, i18n_get(app->lang, STR_SETTING_INDENT_TYPE));
	ui->indent_type = Rwidget_create(R_WIDGET_COMBO_BOX);
	Rcombo_box_add_item(ui->indent_type, i18n_get(app->lang, STR_INDENT_SPACES));
	Rcombo_box_add_item(ui->indent_type, i18n_get(app->lang, STR_INDENT_TABS));
	Rcombo_box_set_changed_callback(ui->indent_type, settings_combo_changed, ui);
	Rwidget_add_child(row, ui->indent_type);
	settings_spin_row(ui, inner, i18n_get(app->lang, STR_SETTING_TAB_WIDTH), 1, 16, 1, &ui->tab_width);
	settings_check_row(ui, inner, i18n_get(app->lang, STR_SETTING_AUTO_INDENT), &ui->auto_indent);
	settings_check_row(ui, inner, i18n_get(app->lang, STR_SETTING_WORD_WRAP), &ui->word_wrap);
	settings_check_row(ui, inner, i18n_get(app->lang, STR_SETTING_LINE_NUMBERS), &ui->line_numbers);
	settings_check_row(ui, inner, i18n_get(app->lang, STR_SETTING_INDENT_GUIDES), &ui->indent_guides);
	settings_check_row(ui, inner, i18n_get(app->lang, STR_SETTING_SHOW_EOL), &ui->show_eol);
	settings_check_row(ui, inner, i18n_get(app->lang, STR_SETTING_COLUMN_PAD), &ui->column_pad_short);
	settings_spin_row(ui, inner, i18n_get(app->lang, STR_SETTING_MMAP), 0, 4096, 1, &ui->mmap_threshold);
	{
		char text[160];
		snprintf(text, sizeof(text), i18n_get(app->lang, STR_SETTING_MIMALLOC_FMT),
			i18n_get(app->lang, RAVEN_EDITOR_HAVE_MIMALLOC ? STR_COMPILED_IN : STR_NOT_COMPILED_IN));
		settings_check_row(ui, inner, text, &ui->mimalloc);
		if (!RAVEN_EDITOR_HAVE_MIMALLOC) Rwidget_set_enabled(ui->mimalloc, 0);
		snprintf(text, sizeof(text), i18n_get(app->lang, STR_SETTING_STRINGZILLA_FMT),
			i18n_get(app->lang, RAVEN_EDITOR_HAVE_STRINGZILLA ? STR_COMPILED_IN : STR_NOT_COMPILED_IN));
		settings_check_row(ui, inner, text, &ui->stringzilla);
		if (!RAVEN_EDITOR_HAVE_STRINGZILLA) Rwidget_set_enabled(ui->stringzilla, 0);
	}

	Rwidget_add_child(inner, Rlabel_create(i18n_get(app->lang, STR_SETTING_SHORTCUTS_HINT)));
	count = keymap_action_count();
	for (i = 0; i < count; i++) {
		const KeyActionDef* def = &keymap_action_defs(NULL)[i];
		char chord[64], label_text[160];
		const char* action_label;
		if (def->fixed) continue;
		action_label = i18n_action_label(app->lang, def->id);
		if (!action_label) action_label = def->label;
		keymap_chord_to_string(keymap_chord_for(&app->keymap, def->id), chord, sizeof(chord));
		snprintf(label_text, sizeof(label_text), "%s  [%s]", action_label, def->id);
		row = settings_row(inner, label_text);
		ui->shortcut_buttons[i] = Rbutton_create(chord);
		Rwidget_set_size(ui->shortcut_buttons[i], 170, -1);
		Rbutton_set_clicked_callback(ui->shortcut_buttons[i], settings_shortcut_button, ui);
		Rwidget_add_child(row, ui->shortcut_buttons[i]);
	}
	Rwidget_add_child(inner, Rlabel_create(i18n_get(app->lang, STR_SETTING_COLUMN_FIXED)));
	Rwidget_add_child(inner, Rlabel_create(i18n_get(app->lang, STR_SETTING_EDITOR_RESERVED)));
	row = Rwidget_create(R_WIDGET_HBOX);
	Rpanel_set_spacing(row, 8);
	Rwidget_add_child(inner, row);
	reset = Rbutton_create(i18n_get(app->lang, STR_RESET_SHORTCUTS));
	Rbutton_set_clicked_callback(reset, settings_reset_shortcuts, ui);
	Rwidget_add_child(row, reset);

	row = Rwidget_create(R_WIDGET_HBOX);
	Rpanel_set_spacing(row, 10);
	Rwidget_add_child(box, row);
	label = Rlabel_create("");
	ui->status_label = label;
	Rslot_set_fill(label, 1.0f);
	Rwidget_add_child(row, label);
	close = Rbutton_create(i18n_get(app->lang, STR_CLOSE));
	Rbutton_set_clicked_callback(close, settings_close, ui);
	Rwidget_add_child(row, close);

	settings_sync_controls(ui);
	if (app->config_warnings[0]) settings_set_message(ui, app->config_warnings);
	else settings_set_message(ui, i18n_get(app->lang, STR_SETTINGS_DEFAULT_HINT));

	app->settings_dialog = border;
	Rdialog_open(app->window, border, settings_dialog_closed, ui);
	Rwidget_focus(border);
}

/* ---------------------------------------------------------------------------
 *  Find in Files dialog (stage 7)
 * ------------------------------------------------------------------------- */

typedef struct FindFilesUi {
	App* app;
	Rid root, query, dir, result;
} FindFilesUi;

static void findfiles_run(Rid button, void* user_data) {
	FindFilesUi* ui = (FindFilesUi*)user_data;
	FindFilesResult res;
	char text[256];
	(void)button;
	if (!ui) return;
	if (!app_find_in_files(ui->app, Rtext_input_get_text(ui->dir), Rtext_input_get_text(ui->query), &res)) {
		Rlabel_set_text(ui->result, ui->app->message);
		return;
	}
	snprintf(text, sizeof(text), i18n_get(ui->app->lang, STR_FINDFILES_RESULT_FMT), res.matches, res.files_with_matches, res.files_scanned);
	Rlabel_set_text(ui->result, text);
}

static void findfiles_close(Rid button, void* user_data) {
	FindFilesUi* ui = (FindFilesUi*)user_data;
	(void)button;
	if (ui && ui->root != R_INVALID_ID && Rwidget_is_valid(ui->root)) Rdialog_close(ui->root, 1);
}

static void findfiles_closed(Rid content, int result, void* user_data) {
	FindFilesUi* ui = (FindFilesUi*)user_data;
	Document* doc;
	(void)content;
	(void)result;
	if (!ui) return;
	doc = app_active_doc(ui->app);
	if (doc && !ui->app->headless && doc->editor != R_INVALID_ID && Rwidget_is_valid(doc->editor)) Rwidget_focus(doc->editor);
	free(ui);
}

void ui_open_find_files_dialog(App* app) {
	FindFilesUi* ui;
	Rid border, box, row, find, close;
	char default_dir[APP_MAX_PATH];
	char* slash;
	if (!app || app->window == R_INVALID_ID || app->headless) return;
	if (Rwindow_has_dialog(app->window)) return;
	ui = (FindFilesUi*)calloc(1, sizeof(*ui));
	if (!ui) return;
	ui->app = app;
	border = Rwidget_create(R_WIDGET_BORDER);
	ui->root = border;
	Rborder_set_padding(border, 16, 16, 16, 16);
	box = Rwidget_create(R_WIDGET_VBOX);
	Rpanel_set_spacing(box, 10);
	Rwidget_add_child(border, box);
	Rwidget_add_child(box, Rlabel_create(i18n_get(app->lang, STR_FINDFILES_TITLE)));

	row = Rwidget_create(R_WIDGET_HBOX);
	Rpanel_set_spacing(row, 8);
	Rwidget_add_child(box, row);
	Rwidget_add_child(row, Rlabel_create(i18n_get(app->lang, STR_FINDFILES_TEXT)));
	ui->query = Rwidget_create(R_WIDGET_TEXT_INPUT);
	Rwidget_set_size(ui->query, 320, 30);
	Rwidget_add_child(row, ui->query);

	default_dir[0] = '\0';
	{
		Document* doc = app_active_doc(app);
		if (doc && doc->path[0]) {
			snprintf(default_dir, sizeof(default_dir), "%s", doc->path);
			slash = strrchr(default_dir, '/');
			if (slash) {
				if (slash == default_dir) default_dir[1] = '\0';
				else *slash = '\0';
			} else {
				snprintf(default_dir, sizeof(default_dir), ".");
			}
		} else {
			snprintf(default_dir, sizeof(default_dir), ".");
		}
	}
	row = Rwidget_create(R_WIDGET_HBOX);
	Rpanel_set_spacing(row, 8);
	Rwidget_add_child(box, row);
	Rwidget_add_child(row, Rlabel_create(i18n_get(app->lang, STR_FINDFILES_FOLDER)));
	ui->dir = Rwidget_create(R_WIDGET_TEXT_INPUT);
	Rwidget_set_size(ui->dir, 380, 30);
	Rtext_input_set_text(ui->dir, default_dir);
	Rwidget_add_child(row, ui->dir);

	ui->result = Rlabel_create("");
	Rwidget_add_child(box, ui->result);

	row = Rwidget_create(R_WIDGET_HBOX);
	Rpanel_set_spacing(row, 8);
	Rwidget_add_child(box, row);
	close = Rbutton_create(i18n_get(app->lang, STR_CLOSE));
	Rbutton_set_clicked_callback(close, findfiles_close, ui);
	Rslot_set_halign(close, R_HALIGN_RIGHT);
	Rwidget_add_child(row, close);
	find = Rbutton_create(i18n_get(app->lang, STR_FINDFILES_FIND));
	Rbutton_set_clicked_callback(find, findfiles_run, ui);
	Rwidget_add_child(row, find);

	Rdialog_open(app->window, border, findfiles_closed, ui);
	Rwidget_focus(ui->query);
}


/* ---------------------------------------------------------------------------
 *  Message dialogs (translated buttons; Raven's Rmessage_box has hardcoded
 *  English button labels, so the two prompts the application needs are built
 *  here with its own texts).
 * ------------------------------------------------------------------------- */

static void ui_msg_result(Rid button, void* user_data) {
	int result = (int)(intptr_t)user_data;
	Rdialog_close(button, result);
}

int ui_ask_unsaved(App* app) {
	Rid border, box, row, title, text, cancel, discard, save;
	if (!app || app->window == R_INVALID_ID || app->headless) return 1;
	border = Rwidget_create(R_WIDGET_BORDER);
	Rborder_set_padding(border, 20, 20, 20, 20);
	box = Rwidget_create(R_WIDGET_VBOX);
	Rpanel_set_spacing(box, 14);
	Rwidget_add_child(border, box);
	title = Rlabel_create(i18n_get(app->lang, STR_UNSAVED_TITLE));
	Rwidget_add_child(box, title);
	text = Rlabel_create(i18n_get(app->lang, STR_UNSAVED_TEXT));
	Rlabel_set_wrap(text, 1);
	Rwidget_set_size(text, 380, -1);
	Rwidget_add_child(box, text);
	row = Rwidget_create(R_WIDGET_HBOX);
	Rpanel_set_spacing(row, 8);
	Rwidget_add_child(box, row);
	cancel = Rbutton_create(i18n_get(app->lang, STR_CANCEL));
	Rbutton_set_clicked_callback(cancel, ui_msg_result, (void*)(intptr_t)0);
	Rslot_set_halign(cancel, R_HALIGN_RIGHT);
	Rwidget_add_child(row, cancel);
	discard = Rbutton_create(i18n_get(app->lang, STR_DISCARD));
	Rbutton_set_clicked_callback(discard, ui_msg_result, (void*)(intptr_t)1);
	Rwidget_add_child(row, discard);
	save = Rbutton_create(i18n_get(app->lang, STR_MENU_SAVE));
	Rbutton_set_clicked_callback(save, ui_msg_result, (void*)(intptr_t)2);
	Rwidget_add_child(row, save);
	return Rdialog_run(app->window, border);
}

void ui_open_about_dialog(App* app) {
	Rid border, box, row, title, text, close;
	if (!app || app->window == R_INVALID_ID || app->headless) return;
	if (Rwindow_has_dialog(app->window)) return;
	border = Rwidget_create(R_WIDGET_BORDER);
	Rborder_set_padding(border, 20, 20, 20, 20);
	box = Rwidget_create(R_WIDGET_VBOX);
	Rpanel_set_spacing(box, 12);
	Rwidget_add_child(border, box);
	title = Rlabel_create(i18n_get(app->lang, STR_ABOUT_TITLE));
	Rwidget_add_child(box, title);
	text = Rlabel_create(i18n_get(app->lang, STR_ABOUT_TEXT));
	Rlabel_set_wrap(text, 1);
	Rwidget_set_size(text, 380, -1);
	Rwidget_add_child(box, text);
	row = Rwidget_create(R_WIDGET_HBOX);
	Rpanel_set_spacing(row, 8);
	Rwidget_add_child(box, row);
	close = Rbutton_create(i18n_get(app->lang, STR_CLOSE));
	Rbutton_set_clicked_callback(close, ui_msg_result, (void*)(intptr_t)1);
	Rslot_set_halign(close, R_HALIGN_RIGHT);
	Rwidget_add_child(row, close);
	Rdialog_open(app->window, border, NULL, NULL);
}
