/*
 * app.c - documents, file actions, status and the action dispatcher.
 */
#include "app.h"
#include "ui.h"
#include "lineedit.h"
#ifdef _WIN32
#include <windows.h>
#endif

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 *  Small helpers
 * ------------------------------------------------------------------------- */

static const char* base_name(const char* path) {
	const char* slash = strrchr(path, '/');
	const char* backslash = strrchr(path, '\\');
	if (backslash && (!slash || backslash > slash)) slash = backslash;
	return slash ? slash + 1 : path;
}

static void copy_string(char* dst, size_t cap, const char* src) {
	if (!cap) return;
	if (!src) src = "";
	snprintf(dst, cap, "%s", src);
}

EolMode app_detect_eol(const char* text, size_t length) {
	return fileload_detect_eol(text, length);
}

/* Converts '\n' text to CRLF; returns a malloc'd string. */
char* app_text_to_crlf(const char* text, size_t length, size_t* out_length) {
	size_t i, newlines = 0, out = 0;
	char* result;
	for (i = 0; i < length; i++) if (text[i] == '\n') newlines++;
	result = (char*)malloc(length + newlines + 1);
	if (!result) return NULL;
	for (i = 0; i < length; i++) {
		if (text[i] == '\n') result[out++] = '\r';
		result[out++] = text[i];
	}
	result[out] = '\0';
	if (out_length) *out_length = out;
	return result;
}

/* ---------------------------------------------------------------------------
 *  Lifecycle
 * ------------------------------------------------------------------------- */

int app_init(App* app, int headless) {
	if (!app) return 0;
	memset(app, 0, sizeof(*app));
	app->headless = headless ? 1 : 0;
	app->active = -1;
	app->tab_view = R_INVALID_ID;
	app->content_slot = R_INVALID_ID;
	app->single_host = R_INVALID_ID;
	app->window_mode = WINDOW_MODE_TABS;
	app->show_line_numbers = 1;
	app->word_wrap = 0;
	app->show_eol = 1;
	app->mmap_threshold = FILELOAD_DEFAULT_MMAP_THRESHOLD;
	app->last_load_fallback = FILELOAD_FALLBACK_NONE;
	colsel_init(&app->column);
	app->tab_width = 4;
	app->column_pad_short = 1;
	keymap_init_defaults(&app->keymap);
	settings_defaults(&app->settings);
	app->applied_window_width = app->settings.window_width;
	app->applied_window_height = app->settings.window_height;
	app->window_size_dirty = 0;
	app->show_line_numbers = app->settings.line_numbers;
	app->word_wrap = app->settings.word_wrap;
	app->show_eol = app->settings.show_eol;
	app->tab_width = app->settings.tab_width;
	app->column_pad_short = app->settings.column_pad_short;
	app->mmap_threshold = (size_t)app->settings.mmap_threshold_mb * 1024u * 1024u;
	app->lang = i18n_detect_system_lang();
	app->config_load_result = SETTINGS_LOAD_MISSING;
	app->settings_dialog = R_INVALID_ID;
	app->context_menu = R_INVALID_ID;
	{
		int ci;
		for (ci = 0; ci < 8; ci++) app->context_items[ci] = R_INVALID_ID;
	}
	app->custom_font = R_INVALID_ID;
	app->active_font = R_INVALID_ID;
	app->font_load_failed = 0;
	app->new_tab_pending = 0;
	app->auto_extra_scale = 1.0f;
	app->auto_extra_scale_ready = 0;
	app->look_applied = 0;
	app->applied_dark = 0;
	app->font_overrides_look = 0;
	app->font_state_ready = 0;
	app->loaded_font_family[0] = '\0';
	app->registered_count = 0;
	{
		int i;
		for (i = 0; i < KEYMAP_MAX_ACTIONS; i++) app->menu_items[i] = R_INVALID_ID;
	}
	app->last_line = -1;
	app->last_col = -1;
	app->last_doc = -1;
	/* A language of our own for INI files (Raven has no INI description built in). */
	{
		RLanguageDesc ini;
		memset(&ini, 0, sizeof(ini));
		ini.name = "INI";
		ini.extensions = "ini;cfg;conf";
		ini.constants = "true false yes no on off";
		ini.line_comment = ";";
		ini.string_quotes = "\"";
		ini.flags = R_LANGUAGE_IGNORE_CASE;
		Rlanguage_register(&ini);
	}
	return 1;
}

void app_shutdown(App* app) {
	int i;
	if (!app) return;
	if (app->context_menu != R_INVALID_ID && Rwidget_is_valid(app->context_menu)) Rwidget_destroy(app->context_menu);
	app->context_menu = R_INVALID_ID;
	for (i = 0; i < 8; i++) app->context_items[i] = R_INVALID_ID;
	if (app->custom_font != R_INVALID_ID && Rfont_is_valid(app->custom_font)) Rfont_destroy(app->custom_font);
	app->custom_font = R_INVALID_ID;
	app->active_font = R_INVALID_ID;
	app->font_state_ready = 0;
	app->loaded_font_family[0] = '\0';
	for (i = 0; i < app->doc_count; i++) {
		if (app->docs[i]) {
			free(app->docs[i]);
			app->docs[i] = NULL;
		}
	}
	app->doc_count = 0;
	app->active = -1;
}

static void app_apply_look_and_fonts(App* app);

static int app_clamp_int(int value, int low, int high) {
	if (value < low) return low;
	if (value > high) return high;
	return value;
}

Rid app_create_window(App* app) {
	if (!app) return R_INVALID_ID;
	/* No spring/glide animations: a caret move or focus change snaps in one frame
	 * instead of keeping the window animating at frame rate (important over RDP). */
	if (Ris_initialized()) Rset_animations_enabled(R_FALSE);
	if (Ris_initialized()) app_apply_look_and_fonts(app);
	i18n_apply_raven_locale(app->lang);
	app_bind_actions(app);
	app->window = ui_build(app);
	if (app->window != R_INVALID_ID) {
		app->applied_window_width = app_clamp_int(app->settings.window_width, 400, 7680);
		app->applied_window_height = app_clamp_int(app->settings.window_height, 300, 4320);
	}
	return app->window;
}

/* ---------------------------------------------------------------------------
 *  Documents
 * ------------------------------------------------------------------------- */

Document* app_doc_by_editor(App* app, Rid editor) {
	int i;
	if (!app) return NULL;
	for (i = 0; i < app->doc_count; i++) {
		if (app->docs[i] && app->docs[i]->editor == editor) return app->docs[i];
	}
	return NULL;
}

Document* app_active_doc(App* app) {
	if (!app || app->active < 0 || app->active >= app->doc_count) return NULL;
	return app->docs[app->active];
}

void app_set_line_numbers(App* app, int on) {
	int i;
	if (!app) return;
	app->show_line_numbers = on ? 1 : 0;
	for (i = 0; i < app->doc_count; i++) app_apply_view_options(app, app->docs[i]);
	ui_sync_view_menu(app);
}

void app_set_word_wrap(App* app, int on) {
	int i;
	if (!app) return;
	app->word_wrap = on ? 1 : 0;
	for (i = 0; i < app->doc_count; i++) app_apply_view_options(app, app->docs[i]);
	ui_sync_view_menu(app);
}

void app_set_show_eol(App* app, int on) {
	if (!app) return;
	app->show_eol = on ? 1 : 0;
	ui_sync_view_menu(app);
	app_refresh_status(app);
}

void app_apply_view_options(App* app, Document* doc) {
	if (!app || !doc) return;
	bridge_set_line_numbers(&doc->bridge, app->show_line_numbers);
	bridge_set_word_wrap(&doc->bridge, app->word_wrap);
}

Document* app_new_tab(App* app, const char* title) {
	Document* doc;
	Rid editor;
	int index;
	if (!app || app->doc_count >= APP_MAX_DOCS) return NULL;
	if (app->column.active) app_column_exit(app);
	editor = Rtext_editor_create("");
	if (editor == R_INVALID_ID) return NULL;
	doc = (Document*)calloc(1, sizeof(*doc));
	if (!doc) {
		Rwidget_destroy(editor);
		return NULL;
	}
	doc->editor = editor;
	if (app->context_menu != R_INVALID_ID && Rwidget_is_valid(app->context_menu)) Rwidget_set_context_menu(editor, app->context_menu);
	bridge_init(&doc->bridge, editor);
	doc->eol = EOL_LF;
	doc->encoding = (TextEncoding)app->settings.encoding;
	bridge_set_placeholder(&doc->bridge, i18n_get(app->lang, STR_PLACEHOLDER));
	bridge_set_changed_callback(&doc->bridge, app_on_editor_changed, app);
	bridge_set_event_callback(&doc->bridge, app_on_editor_event, app);
	app_apply_settings_to_doc(app, doc);

	if (app->window_mode == WINDOW_MODE_SINGLE) {
		if (app->doc_count > 0 || app->single_host == R_INVALID_ID || !Rwidget_is_valid(app->single_host)) {
			Rwidget_destroy(editor);
			free(doc);
			return NULL;
		}
		Rslot_set_fill(editor, 1.0f);
		Rwidget_add_child(app->single_host, editor);
		index = 0;
	} else {
		index = Rtab_view_add_tab(app->tab_view, title ? title : i18n_get(app->lang, STR_UNTITLED), editor);
		if (index < 0) {
			Rwidget_destroy(editor);
			free(doc);
			return NULL;
		}
	}
	app->docs[app->doc_count++] = doc;
	app->new_tab_pending = 0;
	app->auto_extra_scale = 1.0f;
	app->auto_extra_scale_ready = 0;
	app->look_applied = 0;
	app->applied_dark = 0;
	app->font_overrides_look = 0;
	app->font_state_ready = 0;
	app->loaded_font_family[0] = '\0';
	app->active = index;
	if (app->window_mode == WINDOW_MODE_TABS) Rtab_view_set_active(app->tab_view, index);
	if (!app->headless) Rwidget_focus(editor);
	app_update_title(app);
	return doc;
}

static int can_discard_document(App* app, Document* doc);

/* Destroys and removes the active document without asking (the caller checked). */
static void app_remove_active_doc(App* app) {
	Document* doc = app_active_doc(app);
	int i;
	if (!app || !doc) return;
	if (app->column.active) app_column_exit(app);
	if (doc->editor != R_INVALID_ID && Rwidget_is_valid(doc->editor)) Rwidget_destroy(doc->editor);
	free(doc);
	for (i = app->active; i + 1 < app->doc_count; i++) app->docs[i] = app->docs[i + 1];
	app->doc_count--;
	app->docs[app->doc_count] = NULL;
	app->active = -1;
}

Document* app_open_path(App* app, const char* path) {
	FileLoadOptions opts;
	LoadedFile loaded;
	char* text;
	Document* doc;
	const char* language;
	EolMode eol;
	if (!app || !path || !path[0]) return NULL;
	memset(&opts, 0, sizeof(opts));
	opts.mmap_threshold = app->mmap_threshold;
	opts.force_heap = app->force_heap;
	opts.force_mmap_fail = app->force_mmap_fail;
	if (!fileload_load(path, &opts, &loaded)) {
		app_set_status(app, i18n_get(app->lang, STR_CANNOT_READ_FMT), path);
		return NULL;
	}
	app->last_load_fallback = (int)loaded.fallback;
	{
		TextEncoding detected = ENC_UTF8;
		size_t utf8_length = 0;
		if ((TextEncoding)app->settings.encoding == ENC_UTF8 && encoding_is_valid_utf8(loaded.raw, loaded.size)) {
			/* fast path: valid UTF-8, no conversion; heap files move their buffer without a copy */
			eol = fileload_detect_eol(loaded.raw, loaded.size);
			text = fileload_take_text(&loaded);
			if (text) utf8_length = loaded.size;
		} else {
			text = encoding_decode(loaded.raw, loaded.size, (TextEncoding)app->settings.encoding, &detected, &utf8_length);
			if (text) eol = fileload_detect_eol(text, utf8_length);
		}
		if (!text) {
			fileload_unload(&loaded);
			app_set_status(app, i18n_get(app->lang, STR_OOM_READ_FMT), path);
			return NULL;
		}
		if (app->window_mode == WINDOW_MODE_SINGLE && app->doc_count > 0) {
			if (!can_discard_document(app, app_active_doc(app))) {
				free(text);
				fileload_unload(&loaded);
				return NULL;
			}
			app_remove_active_doc(app);
		}
		doc = app_new_tab(app, base_name(path));
		if (!doc) {
			free(text);
			fileload_unload(&loaded);
			return NULL;
		}
		app->loading++;
		bridge_set_text(&doc->bridge, text);
		doc->eol = eol;
		doc->encoding = detected;
		app->loading--;
		free(text);
	}
	fileload_unload(&loaded);

	copy_string(doc->path, sizeof(doc->path), path);
	language = Rlanguage_for_file(path);
	copy_string(doc->language, sizeof(doc->language), language ? language : "");
	bridge_set_language(&doc->bridge, doc->language[0] ? doc->language : NULL);
	doc->modified = 0;
	app_update_title(app);
	app_set_status(app, i18n_get(app->lang, STR_OPENED_FMT), path);
	if (!app->headless) Rwidget_focus(doc->editor);
	return doc;
}

int app_save_document(App* app, Document* doc, int save_as, const char* forced_path) {
	char target[APP_MAX_PATH];
	const char* text;
	size_t length, write_length;
	char* crlf_text = NULL;
	const char* payload;
	if (!app || !doc) return 0;
	copy_string(target, sizeof(target), forced_path ? forced_path : doc->path);
	if (save_as || !target[0]) {
		if (forced_path && forced_path[0]) {
			copy_string(target, sizeof(target), forced_path);
		} else {
			RFileDialogDesc desc;
			const char* chosen;
			if (app->headless) return 0;
			memset(&desc, 0, sizeof(desc));
			desc.parent = app->window;
			desc.title = i18n_get(app->lang, STR_SAVE_DIALOG_TITLE);
			desc.file_name = doc->path[0] ? base_name(doc->path) : "untitled.txt";
			desc.default_extension = "txt";
			chosen = Rfile_dialog_save(&desc);
			if (!chosen) return 0;
			copy_string(target, sizeof(target), chosen);
		}
	}
	text = Rtext_editor_get_text(doc->editor);
	length = (size_t)Rtext_editor_get_length(doc->editor);
	if (doc->encoding == ENC_UTF8 && doc->eol != EOL_CRLF) {
		/* fast path: the editor text is already the bytes to write */
		payload = text;
		write_length = length;
		crlf_text = NULL;
	} else {
		size_t encoded_length = 0;
		char* encoded = encoding_encode(text, length, doc->encoding, &encoded_length);
		if (!encoded) {
			app_set_status(app, "%s", i18n_get(app->lang, STR_OOM));
			return 0;
		}
		payload = encoded;
		write_length = encoded_length;
		if (doc->eol == EOL_CRLF) {
			crlf_text = app_text_to_crlf(encoded, encoded_length, &write_length);
			free(encoded);
			encoded = NULL;
			if (!crlf_text) {
				app_set_status(app, "%s", i18n_get(app->lang, STR_OOM));
				return 0;
			}
			payload = crlf_text;
		} else {
			crlf_text = encoded; /* freed below with the payload */
		}
	}
	if (!fileload_save_atomic(target, payload, write_length)) {
		free(crlf_text);
		app_set_status(app, i18n_get(app->lang, STR_CANNOT_WRITE_FMT), target);
		return 0;
	}
	free(crlf_text);
	if (strcmp(target, doc->path) != 0) {
		const char* language;
		copy_string(doc->path, sizeof(doc->path), target);
		language = Rlanguage_for_file(target);
		copy_string(doc->language, sizeof(doc->language), language ? language : "");
		bridge_set_language(&doc->bridge, doc->language[0] ? doc->language : NULL);
	}
	doc->modified = 0;
	app_update_title(app);
	app_set_status(app, i18n_get(app->lang, STR_SAVED_FMT), doc->path);
	return 1;
}

/* Can the document be thrown away? In a GUI asks the user; headless says yes. */
static int can_discard_document(App* app, Document* doc) {
	int result;
	if (!doc || !doc->modified) return 1;
	if (app->headless) return 1;
	result = ui_ask_unsaved(app);
	if (result == 2) return app_save_document(app, doc, 0, NULL);
	if (result == 1) return 1;
	return 0;
}

static void app_activate_index(App* app, int index) {
	Document* doc;
	if (!app || app->doc_count <= 0) return;
	if (index < 0 || index >= app->doc_count) return;
	if (index != app->active) {
		app_column_exit(app);
		}
	app->active = index;
	if (app->window_mode == WINDOW_MODE_TABS && app->tab_view != R_INVALID_ID && Rwidget_is_valid(app->tab_view))
		Rtab_view_set_active(app->tab_view, index);
	doc = app_active_doc(app);
	if (doc && !app->headless) Rwidget_focus(doc->editor);
	app_update_title(app);
	app_refresh_status(app);
}

int app_close_doc(App* app, int index) {
	Document* doc;
	int i, next_active, old_active;
	if (!app || index < 0 || index >= app->doc_count) return 0;
	old_active = app->active;
	if (index == app->active) app_column_exit(app);
	doc = app->docs[index];
	if (!can_discard_document(app, doc)) return 0;
	if (doc->editor != R_INVALID_ID && Rwidget_is_valid(doc->editor)) Rwidget_destroy(doc->editor);
	free(doc);
	for (i = index; i + 1 < app->doc_count; i++) app->docs[i] = app->docs[i + 1];
	app->doc_count--;
	app->docs[app->doc_count] = NULL;
	if (app->doc_count == 0) {
		app->active = -1;
		app_new_tab(app, NULL);
		return 1;
	}
	if (index < old_active) next_active = old_active - 1;
	else if (index == old_active) next_active = index < app->doc_count ? index : app->doc_count - 1;
	else next_active = old_active;
	if (next_active < 0) next_active = 0;
	if (next_active >= app->doc_count) next_active = app->doc_count - 1;
	app_activate_index(app, next_active);
	return 1;
}

void app_goto_line(App* app, Document* doc, int line_1based) {
	int count;
	EdPos pos;
	if (!app || !doc || !bridge_is_valid(&doc->bridge)) return;
	if (app->column.active) app_column_exit(app);
	count = bridge_line_count(&doc->bridge);
	if (count < 1) count = 1;
	if (line_1based < 1) line_1based = 1;
	if (line_1based > count) line_1based = count;
	pos.line = line_1based - 1;
	pos.col = 0;
	bridge_set_cursor(&doc->bridge, pos);
	bridge_scroll_to_line(&doc->bridge, pos.line);
	if (!app->headless) Rwidget_focus(doc->editor);
	app_refresh_status(app);
}

/* ---------------------------------------------------------------------------
 *  Title and status
 * ------------------------------------------------------------------------- */

void app_update_title(App* app) {
	int i;
	char title[APP_MAX_PATH + 64];
	Document* active = app_active_doc(app);
	for (i = 0; i < app->doc_count; i++) {
		Document* doc = app->docs[i];
		char tab_title[APP_MAX_PATH + 16];
		const char* name;
		if (!doc) continue;
		name = doc->path[0] ? base_name(doc->path) : i18n_get(app->lang, STR_UNTITLED);
		snprintf(tab_title, sizeof(tab_title), "%s%s", name, doc->modified ? " *" : "");
		if (app->tab_view != R_INVALID_ID && Rwidget_is_valid(app->tab_view) && doc->editor != R_INVALID_ID)
			Rtab_view_set_tab_title(app->tab_view, doc->editor, tab_title);
	}
	if (!active) {
		snprintf(title, sizeof(title), "%s", i18n_get(app->lang, STR_APP_TITLE));
	} else {
		const char* name = active->path[0] ? base_name(active->path) : i18n_get(app->lang, STR_UNTITLED);
		snprintf(title, sizeof(title), "%s%s - %s", name, active->modified ? " *" : "", i18n_get(app->lang, STR_APP_TITLE));
	}
	if (app->window != R_INVALID_ID && Rwindow_is_valid(app->window)) Rwindow_set_title(app->window, title);
}

void app_set_status(App* app, const char* fmt, ...) {
	va_list args;
	if (!app) return;
	va_start(args, fmt);
	vsnprintf(app->message, sizeof(app->message), fmt, args);
	va_end(args);
	if (app->status != R_INVALID_ID && Rwidget_is_valid(app->status)) Rlabel_set_text(app->status, app->message);
}

void app_refresh_status(App* app) {
	Document* doc = app_active_doc(app);
	char text[128];
	if (!app) return;
	if (doc && bridge_is_valid(&doc->bridge)) {
		EdPos cursor = bridge_get_cursor(&doc->bridge);
		if (app->position_label != R_INVALID_ID && Rwidget_is_valid(app->position_label)) {
			if (app->column.active) {
				int first, last, left, right;
				colsel_bounds(&app->column, &first, &last, &left, &right);
				snprintf(text, sizeof(text), i18n_get(app->lang, STR_POSITION_COL_FMT), cursor.line + 1, cursor.col + 1, left, right);
			} else {
				snprintf(text, sizeof(text), i18n_get(app->lang, STR_POSITION_FMT), cursor.line + 1, cursor.col + 1);
			}
			Rlabel_set_text(app->position_label, text);
		}
		if (app->eol_label != R_INVALID_ID && Rwidget_is_valid(app->eol_label)) {
			const char* eol = doc->eol == EOL_CRLF ? "CRLF" : (doc->eol == EOL_MIXED ? i18n_get(app->lang, STR_MIXED_EOL) : "LF");
			Rlabel_set_text(app->eol_label, app->show_eol ? eol : "");
		}
		if (app->encoding_label != R_INVALID_ID && Rwidget_is_valid(app->encoding_label)) {
			Rlabel_set_text(app->encoding_label, encoding_name(doc->encoding));
		}
		if (app->language_label != R_INVALID_ID && Rwidget_is_valid(app->language_label)) {
			Rlabel_set_text(app->language_label, doc->language[0] ? doc->language : i18n_get(app->lang, STR_PLAIN_TEXT));
		}
		app->last_line = cursor.line;
		app->last_col = cursor.col;
		app->last_doc = app->active;
	}
}

/* ---------------------------------------------------------------------------
 *  Line editing actions (stage 3)
 * ------------------------------------------------------------------------- */

const char* app_comment_token(Document* doc, const char** out_end) {
	RLanguageDesc desc;
	if (out_end) *out_end = NULL;
	if (!doc) return NULL;
	if (doc->language[0] && Rlanguage_get(doc->language, &desc)) {
		if (desc.line_comment && desc.line_comment[0]) return desc.line_comment;
		if (desc.block_comment_start && desc.block_comment_start[0] &&
			desc.block_comment_end && desc.block_comment_end[0]) {
			if (out_end) *out_end = desc.block_comment_end;
			return desc.block_comment_start;
		}
		return NULL;
	}
	/* plain text has no language: use the shell-style hash, as many editors do */
	return "#";
}

static EdPos pos_min(EdPos a, EdPos b) {
	if (a.line != b.line) return a.line < b.line ? a : b;
	return a.col <= b.col ? a : b;
}

static EdPos pos_max(EdPos a, EdPos b) {
	if (a.line != b.line) return a.line > b.line ? a : b;
	return a.col >= b.col ? a : b;
}

static void app_get_caret_anchor(Document* doc, EdPos* caret, EdPos* anchor) {
	EdPos from, to;
	*caret = bridge_get_cursor(&doc->bridge);
	if (bridge_get_selection(&doc->bridge, &from, &to)) {
		if (caret->line == from.line && caret->col == from.col) *anchor = to;
		else *anchor = from;
	} else {
		*anchor = *caret;
	}
}

/* Lines touched by the selection (or the caret line). A selection ending at
 * column 0 of a later line does not include that line. */
static void app_selection_lines(Document* doc, EdPos caret, EdPos anchor, int* first, int* last) {
	EdPos from = pos_min(caret, anchor), to = pos_max(caret, anchor);
	int count = bridge_line_count(&doc->bridge);
	int f = from.line, l = to.line;
	if (count < 1) count = 1;
	if (to.col == 0 && to.line > from.line) l--;
	if (f < 0) f = 0;
	if (l >= count) l = count - 1;
	if (f >= count) f = count - 1;
	if (l < f) l = f;
	*first = f;
	*last = l;
}

static int app_extract_block(Document* doc, int first, int last, LineEditBlock* block) {
	int line;
	lineedit_block_init(block);
	for (line = first; line <= last; line++) {
		const char* text = bridge_line(&doc->bridge, line);
		if (!text) text = "";
		if (!lineedit_block_push(block, text)) {
			lineedit_block_free(block);
			return 0;
		}
	}
	return 1;
}

/* Replaces lines [first, last] of the document by `joined`. */
static int app_replace_line_block(Document* doc, int first, int last, const char* joined, size_t joined_len, int new_line_count) {
	int count = bridge_line_count(&doc->bridge);
	int has_following = last + 1 < count;
	int needs_newline = has_following && new_line_count > 0;
	EdPos from, to;
	char* payload;
	size_t payload_len = joined_len + (needs_newline ? 1 : 0);
	from.line = first;
	from.col = 0;
	if (has_following) {
		to.line = last + 1;
		to.col = 0;
	} else {
		to.line = last;
		to.col = bridge_line_length(&doc->bridge, last);
	}
	payload = (char*)malloc(payload_len + 1);
	if (!payload) return 0;
	if (joined_len) memcpy(payload, joined, joined_len);
	if (needs_newline) payload[joined_len] = '\n';
	payload[payload_len] = '\0';
	bridge_replace_range(&doc->bridge, from, to, payload);
	free(payload);
	return 1;
}

static void app_line_delete(App* app, Document* doc, EdPos caret, EdPos anchor) {
	LineEditBlock block;
	int first, last, count, new_count;
	char* joined;
	size_t joined_len = 0;
	(void)app;
	app_selection_lines(doc, caret, anchor, &first, &last);
	count = bridge_line_count(&doc->bridge);
	if (last + 1 == count && first > 0) {
		/* deleting at the end of the document: remove the preceding newline too */
		EdPos from, to;
		from.line = first - 1;
		from.col = bridge_line_length(&doc->bridge, first - 1);
		to.line = last;
		to.col = bridge_line_length(&doc->bridge, last);
		bridge_replace_range(&doc->bridge, from, to, "");
		bridge_set_cursor(&doc->bridge, from);
		return;
	}
	if (!app_extract_block(doc, first, last, &block)) return;
	lineedit_delete_lines(&block, 0, block.count - 1);
	{
		int new_lines = block.count;
		joined = lineedit_block_join(&block, &joined_len);
		lineedit_block_free(&block);
		if (!joined) return;
		app_replace_line_block(doc, first, last, joined ? joined : "", joined_len, new_lines);
	}
	free(joined);
	new_count = bridge_line_count(&doc->bridge);
	if (first >= new_count) first = new_count - 1;
	if (first < 0) first = 0;
	bridge_set_cursor(&doc->bridge, (EdPos){ first, 0 });
}

static void app_line_duplicate(App* app, Document* doc, EdPos caret, EdPos anchor) {
	LineEditBlock block;
	int first, last, out_first = 0, out_last = 0;
	char* joined;
	size_t joined_len = 0;
	int new_line, new_col;
	(void)app;
	app_selection_lines(doc, caret, anchor, &first, &last);
	if (!app_extract_block(doc, first, last, &block)) return;
	lineedit_duplicate_lines(&block, 0, block.count - 1, &out_first, &out_last);
	joined = lineedit_block_join(&block, &joined_len);
	{
		int new_lines = block.count;
		lineedit_block_free(&block);
		if (!joined) return;
		app_replace_line_block(doc, first, last, joined, joined_len, new_lines);
	}
	free(joined);
	new_line = last + 1;
	new_col = caret.col;
	if (new_col > bridge_line_length(&doc->bridge, new_line)) new_col = bridge_line_length(&doc->bridge, new_line);
	bridge_set_cursor(&doc->bridge, (EdPos){ new_line, new_col });
}

static void app_line_move(App* app, Document* doc, EdPos caret, EdPos anchor, int delta) {
	LineEditBlock block;
	int first, last, span_first, span_last, count, out_first = 0, out_last = 0;
	int selected;
	char* joined;
	size_t joined_len = 0;
	int had_selection;
	(void)app;
	app_selection_lines(doc, caret, anchor, &first, &last);
	count = bridge_line_count(&doc->bridge);
	selected = last - first + 1;
	if (delta < 0) {
		if (first == 0) return;
		span_first = first - 1;
		span_last = last;
	} else {
		if (last + 1 >= count) return;
		span_first = first;
		span_last = last + 1;
	}
	if (!app_extract_block(doc, span_first, span_last, &block)) return;
	if (!lineedit_move_lines(&block, first - span_first, last - span_first, delta, &out_first, &out_last)) {
		lineedit_block_free(&block);
		return;
	}
	joined = lineedit_block_join(&block, &joined_len);
	{
		int new_lines = block.count;
		lineedit_block_free(&block);
		if (!joined) return;
		app_replace_line_block(doc, span_first, span_last, joined, joined_len, new_lines);
	}
	free(joined);
	had_selection = (caret.line != anchor.line || caret.col != anchor.col);
	caret.line += delta;
	anchor.line += delta;
	if (had_selection) bridge_set_selection(&doc->bridge, anchor, caret);
	else bridge_set_cursor(&doc->bridge, caret);
	(void)selected;
}

static void app_line_delete_to_eol(App* app, Document* doc, EdPos caret, EdPos anchor) {
	EdPos from = pos_min(caret, anchor), to = pos_max(caret, anchor);
	int length;
	(void)app;
	if (from.line != to.line || from.col != to.col) {
		bridge_replace_range(&doc->bridge, from, to, "");
		bridge_set_cursor(&doc->bridge, from);
		return;
	}
	length = bridge_line_length(&doc->bridge, caret.line);
	if (caret.col >= length) return;
	bridge_replace_range(&doc->bridge, caret, (EdPos){ caret.line, length }, "");
	bridge_set_cursor(&doc->bridge, caret);
}

static void app_line_delete_to_bol(App* app, Document* doc, EdPos caret, EdPos anchor) {
	EdPos from = pos_min(caret, anchor), to = pos_max(caret, anchor);
	(void)app;
	if (from.line != to.line || from.col != to.col) {
		bridge_replace_range(&doc->bridge, from, to, "");
		bridge_set_cursor(&doc->bridge, from);
		return;
	}
	if (caret.col <= 0) return;
	bridge_replace_range(&doc->bridge, (EdPos){ caret.line, 0 }, caret, "");
	bridge_set_cursor(&doc->bridge, (EdPos){ caret.line, 0 });
}

static void app_line_toggle_comment(App* app, Document* doc, EdPos caret, EdPos anchor) {
	LineEditBlock block;
	const char* end = NULL;
	const char* token = app_comment_token(doc, &end);
	int first, last, changed;
	char* joined;
	size_t joined_len = 0;
	if (!token) {
		app_set_status(app, "%s", i18n_get(app->lang, STR_NO_COMMENT_SYNTAX));
		return;
	}
	app_selection_lines(doc, caret, anchor, &first, &last);
	if (!app_extract_block(doc, first, last, &block)) return;
	if (end) changed = lineedit_toggle_block_comment(&block, token, end);
	else changed = lineedit_toggle_comment(&block, token);
	if (changed <= 0) {
		lineedit_block_free(&block);
		return;
	}
	joined = lineedit_block_join(&block, &joined_len);
	{
		int new_lines = block.count;
		lineedit_block_free(&block);
		if (!joined) return;
		app_replace_line_block(doc, first, last, joined, joined_len, new_lines);
	}
	free(joined);
	if (caret.col > bridge_line_length(&doc->bridge, caret.line)) caret.col = bridge_line_length(&doc->bridge, caret.line);
	if (anchor.col > bridge_line_length(&doc->bridge, anchor.line)) anchor.col = bridge_line_length(&doc->bridge, anchor.line);
	if (caret.line != anchor.line || caret.col != anchor.col) bridge_set_selection(&doc->bridge, anchor, caret);
	else bridge_set_cursor(&doc->bridge, caret);
}

void app_line_action(App* app, const char* action) {
	Document* doc = app_active_doc(app);
	EdPos caret, anchor;
	if (!app || !doc || !bridge_is_valid(&doc->bridge) || !action) return;
	if (app->column.active) app_column_exit(app);
	app_get_caret_anchor(doc, &caret, &anchor);
	if (strcmp(action, "line.delete") == 0) app_line_delete(app, doc, caret, anchor);
	else if (strcmp(action, "line.duplicate") == 0) app_line_duplicate(app, doc, caret, anchor);
	else if (strcmp(action, "line.move_up") == 0) app_line_move(app, doc, caret, anchor, -1);
	else if (strcmp(action, "line.move_down") == 0) app_line_move(app, doc, caret, anchor, 1);
	else if (strcmp(action, "line.delete_to_eol") == 0) app_line_delete_to_eol(app, doc, caret, anchor);
	else if (strcmp(action, "line.delete_to_bol") == 0) app_line_delete_to_bol(app, doc, caret, anchor);
	else if (strcmp(action, "line.toggle_comment") == 0) app_line_toggle_comment(app, doc, caret, anchor);
	app_refresh_status(app);
}

/* ---------------------------------------------------------------------------
 *  Column mode (stage 4)
 * ------------------------------------------------------------------------- */

int app_column_active(const App* app) {
	return app && app->column.active;
}

static int app_utf8_encode(uint32_t codepoint, char out[5]) {
	if (codepoint < 0x80) {
		out[0] = (char)codepoint;
		out[1] = '\0';
		return 1;
	}
	if (codepoint < 0x800) {
		out[0] = (char)(0xC0 | (codepoint >> 6));
		out[1] = (char)(0x80 | (codepoint & 0x3F));
		out[2] = '\0';
		return 2;
	}
	if (codepoint < 0x10000) {
		out[0] = (char)(0xE0 | (codepoint >> 12));
		out[1] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
		out[2] = (char)(0x80 | (codepoint & 0x3F));
		out[3] = '\0';
		return 3;
	}
	if (codepoint <= 0x10FFFF) {
		out[0] = (char)(0xF0 | (codepoint >> 18));
		out[1] = (char)(0x80 | ((codepoint >> 12) & 0x3F));
		out[2] = (char)(0x80 | ((codepoint >> 6) & 0x3F));
		out[3] = (char)(0x80 | (codepoint & 0x3F));
		out[4] = '\0';
		return 4;
	}
	out[0] = '\0';
	return 0;
}

void app_column_exit(App* app) {
	Document* doc;
	if (!app) return;
	if (!app->column.active && !app->column_dragging && !app->column_sync_pending) return;
	colsel_clear(&app->column);
	app->column_dragging = 0;
	app->column_sync_pending = 0;
	doc = app_active_doc(app);
	if (doc && bridge_is_valid(&doc->bridge)) {
		EdPos caret;
		if (bridge_cursor_count(&doc->bridge) > 1) bridge_clear_extra_cursors(&doc->bridge);
		caret = bridge_get_cursor(&doc->bridge);
		bridge_set_cursor(&doc->bridge, caret);
	}
	app_refresh_status(app);
}

void app_column_apply_visual(App* app, Document* doc) {
	int first, last, left, right, count, n, i, main_index;
	const char** lines;
	int* froms = NULL;
	int* tos = NULL;
	BridgeLineSel* sels;
	if (!app || !doc || !bridge_is_valid(&doc->bridge) || !app->column.active) return;
	colsel_bounds(&app->column, &first, &last, &left, &right);
	count = bridge_line_count(&doc->bridge);
	if (count < 1) return;
	if (first < 0) first = 0;
	if (last >= count) last = count - 1;
	if (first > last) return;
	lines = (const char**)malloc(sizeof(char*) * (size_t)(last - first + 1));
	if (!lines) return;
	for (i = 0; i <= last - first; i++) {
		const char* text = bridge_line(&doc->bridge, first + i);
		lines[i] = text ? text : "";
	}
	if (last - first + 1 > 512) {
		/*
		 * Visual limit: creating one native cursor per line for huge rectangles
		 * is O(lines) inside Raven's multi-cursor layout (measured ~3.8 s for
		 * 10k lines). Above 512 lines the column selection stays in the model
		 * (status bar shows [COL left:right]) and the editor keeps a single
		 * caret; the edit itself still applies to every line in one step.
		 */
		EdPos caret;
		caret.line = app->column.caret.line;
		caret.col = col_line_offset(lines[caret.line - first], left, app->tab_width);
		bridge_set_cursor(&doc->bridge, caret);
		free(lines);
		return;
	}
	n = colmodel_line_offsets(lines, last - first + 1, 0, last - first, left, right, app->tab_width, &froms, &tos);
	if (n <= 0) {
		free(lines);
		free(froms);
		free(tos);
		return;
	}
	sels = (BridgeLineSel*)malloc(sizeof(BridgeLineSel) * (size_t)n);
	if (!sels) {
		free(lines);
		free(froms);
		free(tos);
		return;
	}
	for (i = 0; i < n; i++) {
		sels[i].anchor.line = first + i;
		sels[i].anchor.col = froms[i];
		sels[i].caret.line = first + i;
		sels[i].caret.col = tos[i];
	}
	main_index = app->column.caret.line - first;
	if (main_index < 0) main_index = 0;
	if (main_index >= n) main_index = n - 1;
	bridge_set_line_selections(&doc->bridge, sels, n, main_index);
	free(sels);
	free(lines);
	free(froms);
	free(tos);
}

void app_column_extend_key(App* app, int delta_line, int delta_col) {
	Document* doc;
	if (!app) return;
	doc = app_active_doc(app);
	if (!doc || !bridge_is_valid(&doc->bridge)) return;
	if (!app->column.active) {
		EdPos cur = bridge_get_cursor(&doc->bridge);
		const char* line = bridge_line(&doc->bridge, cur.line);
		int vcol = bridge_offset_to_visual(line ? line : "", cur.col, app->tab_width);
		colsel_begin(&app->column, cur.line, vcol);
	}
	colsel_extend(&app->column, delta_line, delta_col, bridge_line_count(&doc->bridge));
	app_column_apply_visual(app, doc);
	app_refresh_status(app);
}

void app_column_sync_from_editor(App* app, Document* doc) {
	int count, i;
	int min_line = 0, max_line = 0, left = 0, right = 0, have = 0;
	if (!app || !doc || !bridge_is_valid(&doc->bridge)) return;
	count = bridge_cursor_count(&doc->bridge);
	if (count < 1) {
		colsel_clear(&app->column);
		return;
	}
	for (i = 0; i < count; i++) {
		EdPos caret, anchor;
		int caret_v, anchor_v;
		const char* line;
		if (!bridge_get_cursor_at(&doc->bridge, i, &caret, &anchor)) continue;
		line = bridge_line(&doc->bridge, caret.line);
		caret_v = bridge_offset_to_visual(line ? line : "", caret.col, app->tab_width);
		line = bridge_line(&doc->bridge, anchor.line);
		anchor_v = bridge_offset_to_visual(line ? line : "", anchor.col, app->tab_width);
		if (!have) {
			min_line = max_line = caret.line;
			left = right = caret_v;
			have = 1;
		} else {
			if (caret.line < min_line) min_line = caret.line;
			if (caret.line > max_line) max_line = caret.line;
		}
		if (anchor.line < min_line) min_line = anchor.line;
		if (anchor.line > max_line) max_line = anchor.line;
		if (caret_v < left) left = caret_v;
		if (caret_v > right) right = caret_v;
		if (anchor_v < left) left = anchor_v;
		if (anchor_v > right) right = anchor_v;
	}
	if (!have) {
		colsel_clear(&app->column);
		return;
	}
	colsel_begin(&app->column, min_line, left);
	colsel_set_caret(&app->column, max_line, right);
	app_column_apply_visual(app, doc);
	app_refresh_status(app);
}

void app_column_insert_text(App* app, const char* text) {
	Document* doc;
	LineEditBlock block;
	ColEditResult res;
	int first, last, left, right, new_col;
	if (!app || !text) return;
	doc = app_active_doc(app);
	if (!doc || !bridge_is_valid(&doc->bridge) || !app->column.active) return;
	colsel_bounds(&app->column, &first, &last, &left, &right);
	if (!app_extract_block(doc, first, last, &block)) return;
	if (!colmodel_replace((const char**)block.lines, block.count, left, right, text, app->tab_width, app->column_pad_short, &res)) {
		lineedit_block_free(&block);
		return;
	}
	lineedit_block_free(&block);
	if (res.changed) {
		app_replace_line_block(doc, first, last, res.text, res.length, res.line_count);
		new_col = left + col_text_width(text, app->tab_width);
		colsel_begin(&app->column, first, new_col);
		colsel_set_caret(&app->column, last, new_col);
		app_column_apply_visual(app, doc);
		app_refresh_status(app);
	}
	coledit_result_free(&res);
}

void app_column_delete(App* app, int backspace) {
	Document* doc;
	LineEditBlock block;
	ColEditResult res;
	int first, last, left, right, del_left, del_right, new_col;
	if (!app) return;
	doc = app_active_doc(app);
	if (!doc || !bridge_is_valid(&doc->bridge) || !app->column.active) return;
	colsel_bounds(&app->column, &first, &last, &left, &right);
	if (right > left) {
		del_left = left;
		del_right = right;
		new_col = left;
	} else if (backspace) {
		if (left <= 0) return;
		del_left = left - 1;
		del_right = left;
		new_col = left - 1;
	} else {
		del_left = left;
		del_right = left + 1;
		new_col = left;
	}
	if (!app_extract_block(doc, first, last, &block)) return;
	if (!colmodel_delete((const char**)block.lines, block.count, del_left, del_right, app->tab_width, &res)) {
		lineedit_block_free(&block);
		return;
	}
	lineedit_block_free(&block);
	if (res.changed) {
		app_replace_line_block(doc, first, last, res.text, res.length, res.line_count);
		colsel_begin(&app->column, first, new_col);
		colsel_set_caret(&app->column, last, new_col);
		app_column_apply_visual(app, doc);
		app_refresh_status(app);
	}
	coledit_result_free(&res);
}

int app_column_copy(App* app, int cut) {
	Document* doc;
	LineEditBlock block;
	char* copied;
	size_t copied_len = 0;
	int first, last, left, right, rows = 0;
	if (!app) return 0;
	doc = app_active_doc(app);
	if (!doc || !bridge_is_valid(&doc->bridge) || !app->column.active) return 0;
	colsel_bounds(&app->column, &first, &last, &left, &right);
	if (right <= left) return 0;
	if (!app_extract_block(doc, first, last, &block)) return 0;
	copied = colmodel_copy((const char**)block.lines, block.count, left, right, app->tab_width, &copied_len, &rows);
	lineedit_block_free(&block);
	if (!copied) return 0;
	Rclipboard_set_text(copied);
	free(copied);
	if (cut) {
		ColEditResult res;
		if (!app_extract_block(doc, first, last, &block)) return 1;
		if (colmodel_delete((const char**)block.lines, block.count, left, right, app->tab_width, &res)) {
			if (res.changed) {
				app_replace_line_block(doc, first, last, res.text, res.length, res.line_count);
				colsel_begin(&app->column, first, left);
				colsel_set_caret(&app->column, last, left);
				app_column_apply_visual(app, doc);
				app_refresh_status(app);
			}
			coledit_result_free(&res);
		}
		lineedit_block_free(&block);
	}
	return 1;
}

int app_column_paste(App* app) {
	Document* doc;
	const char* clip;
	LineEditBlock block;
	ColEditResult res;
	int first, last, left, right, rows = 1, block_last, i, new_caret_line;
	size_t clip_len;
	if (!app) return 0;
	doc = app_active_doc(app);
	if (!doc || !bridge_is_valid(&doc->bridge) || !app->column.active) return 0;
	clip = Rclipboard_get_text();
	if (!clip || !clip[0]) return 0;
	clip_len = strlen(clip);
	for (i = 0; i < (int)clip_len; i++) if (clip[i] == '\n') rows++;
	colsel_bounds(&app->column, &first, &last, &left, &right);
	block_last = first + rows - 1;
	if (block_last >= bridge_line_count(&doc->bridge)) block_last = bridge_line_count(&doc->bridge) - 1;
	if (!app_extract_block(doc, first, block_last, &block)) return 0;
	if (!colmodel_paste((const char**)block.lines, block.count, left, clip, clip_len, app->tab_width, app->column_pad_short, &res)) {
		lineedit_block_free(&block);
		return 0;
	}
	lineedit_block_free(&block);
	if (res.changed) {
		app_replace_line_block(doc, first, block_last, res.text, res.length, res.line_count);
		new_caret_line = first + rows - 1;
		if (new_caret_line >= bridge_line_count(&doc->bridge)) new_caret_line = bridge_line_count(&doc->bridge) - 1;
		colsel_begin(&app->column, first, left);
		colsel_set_caret(&app->column, new_caret_line, left);
		app_column_apply_visual(app, doc);
		app_refresh_status(app);
	}
	coledit_result_free(&res);
	return 1;
}



int app_find_in_files(App* app, const char* dir, const char* query, FindFilesResult* out) {
	FindFilesResult result;
	int use_sz;
	if (!app || !dir || !query || !query[0]) return 0;
	use_sz = (RAVEN_EDITOR_HAVE_STRINGZILLA && app->settings.enable_stringzilla) ? 1 : 0;
	if (!findfiles_scan_dir(dir, query, use_sz, (size_t)64 * 1024 * 1024, &result)) {
		app_set_status(app, i18n_get(app->lang, STR_CANNOT_SCAN_FMT), dir);
		if (out) memset(out, 0, sizeof(*out));
		return 0;
	}
	if (out) *out = result;
	app_set_status(app, i18n_get(app->lang, STR_FINDFILES_STATUS_FMT), result.matches, result.files_with_matches,
		result.files_scanned, findfiles_backend_name(use_sz));
	return 1;
}


/* ---------------------------------------------------------------------------
 *  System theme and fonts (stage 13)
 * ------------------------------------------------------------------------- */

static int app_contains_dark(const char* text) {
	size_t i;
	if (!text) return 0;
	for (i = 0; text[i]; i++) {
		if ((text[i] == 'd' || text[i] == 'D') && (text[i + 1] == 'a' || text[i + 1] == 'A') &&
			(text[i + 2] == 'r' || text[i + 2] == 'R') && (text[i + 3] == 'k' || text[i + 3] == 'K')) return 1;
	}
	return 0;
}

int app_system_dark(void) {
#ifdef _WIN32
	HKEY key;
	DWORD value = 1, size = sizeof(value), type = 0;
	if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &key) == ERROR_SUCCESS) {
		if (RegQueryValueExA(key, "AppsUseLightTheme", NULL, &type, (LPBYTE)&value, &size) == ERROR_SUCCESS && type == REG_DWORD) {
			RegCloseKey(key);
			return value == 0;
		}
		RegCloseKey(key);
	}
	return 0;
#else
	const char* gtk = getenv("GTK_THEME");
	const char* xdg;
	char path[1024];
	FILE* file;
	char line[256];
	if (gtk && app_contains_dark(gtk)) return 1;
	xdg = getenv("XDG_CONFIG_HOME");
	if (xdg && xdg[0]) snprintf(path, sizeof(path), "%s/gtk-3.0/settings.ini", xdg);
	else {
		const char* home = getenv("HOME");
		if (!home) return 0;
		snprintf(path, sizeof(path), "%s/.config/gtk-3.0/settings.ini", home);
	}
	file = fopen(path, "rb");
	if (!file) return 0;
	while (fgets(line, sizeof(line), file)) {
		if (strstr(line, "gtk-application-prefer-dark-theme") && strstr(line, "=1")) { fclose(file); return 1; }
		if (strstr(line, "gtk-theme-name") && app_contains_dark(line)) { fclose(file); return 1; }
	}
	fclose(file);
	return 0;
#endif
}

static int app_file_readable(const char* path) {
	FILE* file;
	if (!path || !path[0]) return 0;
	file = fopen(path, "rb");
	if (!file) return 0;
	fclose(file);
	return 1;
}

#ifdef _WIN32
static int app_equals_nocase(const char* a, const char* b) {
	while (*a && *b) {
		char ca = *a, cb = *b;
		if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
		if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
		if (ca != cb) return 0;
		a++;
		b++;
	}
	return *a == '\0' && *b == '\0';
}
#endif

int app_resolve_font_path(const char* family, char* out, size_t cap) {
	char cleaned[128];
	size_t i;
	if (!family || !family[0] || !out || cap == 0) return 0;
	out[0] = '\0';
	/* a path to a font file is used directly */
	if (strchr(family, '/') || strchr(family, '\\')) {
		if (app_file_readable(family)) {
			snprintf(out, cap, "%s", family);
			return 1;
		}
		return 0;
	}
#ifdef _WIN32
	for (i = 0; family[i] && i + 1 < sizeof(cleaned); i++) {
		if ((unsigned char)family[i] < 0x20) return 0;
		cleaned[i] = family[i];
	}
	cleaned[i] = '\0';
	{
		/* Installed fonts: HKLM\...\Fonts maps family names to font files. */
		HKEY key;
		DWORD index = 0;
		char folder[MAX_PATH];
		if (GetWindowsDirectoryA(folder, MAX_PATH) > 0 && RegOpenKeyExA(HKEY_LOCAL_MACHINE,
			"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts", 0, KEY_READ, &key) == ERROR_SUCCESS) {
			for (;;) {
				char name[512];
				BYTE data[1024];
				DWORD name_len = sizeof(name), data_len = sizeof(data) - 1, type = 0;
				char* part;
				if (RegEnumValueA(key, index++, name, &name_len, NULL, &type, data, &data_len) != ERROR_SUCCESS) break;
				if (type != REG_SZ && type != REG_EXPAND_SZ) continue;
				data[data_len] = '\0';
				{
					char* paren = strrchr(name, '(');
					if (paren && paren > name) {
						char* p = paren;
						while (p > name && p[-1] == ' ') p--;
						*p = '\0';
					}
				}
				part = name;
				for (;;) {
					char* amp = strstr(part, " & ");
					if (amp) *amp = '\0';
					if (app_equals_nocase(part, cleaned)) {
						const char* file = (const char*)data;
						if (strchr(file, '\\') || strchr(file, '/')) snprintf(out, cap, "%s", file);
						else snprintf(out, cap, "%s\\Fonts\\%s", folder, file);
						RegCloseKey(key);
						return app_file_readable(out);
					}
					if (!amp) break;
					part = amp + 3;
				}
			}
			RegCloseKey(key);
		}
	}
	{
		static const struct { const char* family; const char* file; } fonts[] = {
			{ "Consolas", "consola.ttf" }, { "Courier New", "cour.ttf" }, { "Lucida Console", "lucon.ttf" },
			{ "Microsoft YaHei", "msyh.ttc" }, { "SimSun", "simsun.ttc" }, { "NSimSun", "simsun.ttc" },
			{ "SimHei", "simhei.ttf" }, { "KaiTi", "simkai.ttf" }, { "FangSong", "simfang.ttf" },
			{ "Segoe UI", "segoeui.ttf" }, { "Arial", "arial.ttf" }, { "Tahoma", "tahoma.ttf" },
			{ "Verdana", "verdana.ttf" }, { "Cascadia Mono", "CascadiaMono.ttf" }, { "Cascadia Code", "CascadiaCode.ttf" }
		};
		char folder[MAX_PATH];
		size_t k;
		UINT length = GetWindowsDirectoryA(folder, MAX_PATH);
		if (length == 0 || length >= MAX_PATH - 64) return 0;
		for (k = 0; k < sizeof(fonts) / sizeof(fonts[0]); k++) {
			if (app_equals_nocase(fonts[k].family, cleaned)) {
				snprintf(out, cap, "%s\\Fonts\\%s", folder, fonts[k].file);
				return app_file_readable(out);
			}
		}
		/* try the family as a file name in the Fonts folder */
		snprintf(out, cap, "%s\\Fonts\\%s.ttf", folder, cleaned);
		if (app_file_readable(out)) return 1;
		snprintf(out, cap, "%s\\Fonts\\%s", folder, cleaned);
		return app_file_readable(out);
	}
#else
	/* reject shell metacharacters before using the family in a command */
	for (i = 0; family[i] && i + 1 < sizeof(cleaned); i++) {
		char c = family[i];
		if (c == '\'' || c == '"' || c == ';' || c == '|' || c == '&' || c == '$' || c == '`' || c == '<' || c == '>' || c == '(' || c == ')') return 0;
		cleaned[i] = c;
	}
	cleaned[i] = '\0';
	{
		char command[512];
		FILE* pipe;
		size_t length;
		snprintf(command, sizeof(command), "fc-match -f '%%{file}' '%s:style=Regular' 2>/dev/null", cleaned);
		pipe = popen(command, "r");
		if (!pipe) return 0;
		if (!fgets(out, (int)cap, pipe)) out[0] = '\0';
		pclose(pipe);
		length = strlen(out);
		while (length > 0 && (out[length - 1] == '\n' || out[length - 1] == '\r')) out[--length] = '\0';
		return out[0] != '\0' && app_file_readable(out);
	}
#endif
}


/* Extra UI scale applied on top of the platform DPI. On Windows and on X11
 * with an Xft.dpi resource Raven already scales with the system DPI, so the
 * automatic value is 1.0; when Xft.dpi is missing, common Linux scale hints
 * (GDK_SCALE, QT_SCALE_FACTOR) and the X server resolution are used. */
static float app_auto_extra_scale(void) {
#ifndef _WIN32
	FILE* pipe;
	char line[256];
	const char* value;
	const char* display = getenv("DISPLAY");
	int has_xft_dpi = 0;
	if (!display || !display[0]) return 1.0f; /* no X server: nothing to detect */
	/* Xft.dpi is applied by Raven's X11 platform: when it is set, do not add
	 * anything here (a GDK_SCALE/QT_SCALE_FACTOR in the environment would
	 * otherwise be applied twice). */
	pipe = popen("xrdb -query 2>/dev/null", "r");
	if (pipe) {
		while (fgets(line, sizeof(line), pipe)) {
			if (strncmp(line, "Xft.dpi:", 8) == 0) {
				double dpi = atof(line + 8);
				if (dpi >= 48.0 && dpi <= 960.0) { has_xft_dpi = 1; break; }
			}
		}
		pclose(pipe);
	}
	if (has_xft_dpi) return 1.0f;
	value = getenv("GDK_SCALE");
	if (value && atoi(value) > 0) return (float)atoi(value);
	value = getenv("QT_SCALE_FACTOR");
	if (value && atof(value) > 0.0) return (float)atof(value);
	pipe = popen("xdpyinfo 2>/dev/null | grep -m1 resolution", "r");
	if (pipe) {
		double dpi = 0.0;
		if (fgets(line, sizeof(line), pipe) && sscanf(line, "%lf", &dpi) == 1 && dpi >= 48.0 && dpi <= 960.0) {
			pclose(pipe);
			return (float)(dpi / 96.0);
		}
		pclose(pipe);
	}
#endif
	return 1.0f;
}

/* The native light look paints the editor with a translucent input color over
 * the window, which looks gray next to the border; keep the main input area
 * pure white and brighter than its border. */
static void app_apply_look_colors(int dark) {
	if (!dark) Rtheme_set_color(R_COLOR_INPUT, 1.0f, 1.0f, 1.0f, 1.0f);
}

static void app_apply_look_and_fonts(App* app) {
	Settings* s;
	int dark, need_look;
	Rid font = R_INVALID_ID;
	int failed = 0;
	if (!app) return;
	if (!Ris_initialized()) {
		/* before Rinit: nothing to apply yet; app_create_window applies it once Raven is up */
		app->active_font = R_INVALID_ID;
		app->font_load_failed = 0;
		return;
	}
	s = &app->settings;
	dark = s->theme == 2 || (s->theme == 0 && app_system_dark());
	need_look = !app->look_applied || app->applied_dark != dark;
	if (need_look) {
		Rlook_set(dark ? R_LOOK_NATIVE_DARK : R_LOOK_NATIVE_LIGHT);
		app_apply_look_colors(dark);
		app->look_applied = 1;
		app->applied_dark = dark;
	}
	if (!app->font_state_ready || strcmp(app->loaded_font_family, s->font_family) != 0) {
		/* the font family changed: rebuild the custom font (a font file is read once) */
		if (app->custom_font != R_INVALID_ID) {
			if (Rfont_is_valid(app->custom_font)) Rfont_destroy(app->custom_font);
			app->custom_font = R_INVALID_ID;
		}
		app->active_font = R_INVALID_ID;
		if (s->font_family[0]) {
			if (strcmp(s->font_family, "Roboto") == 0) font = Rfont_get_default();
			else if (strcmp(s->font_family, "Roboto Mono") == 0 || strcmp(s->font_family, "Monospace") == 0) font = Rfont_get_monospace();
			else {
				char path[1024];
				if (app_resolve_font_path(s->font_family, path, sizeof(path))) {
					Rid created = Rfont_create_from_file(path);
					if (created != R_INVALID_ID) {
						app->custom_font = created;
						font = created;
					}
				}
				if (font == R_INVALID_ID) failed = 1;
			}
		}
		app->active_font = font;
		app->font_load_failed = failed;
		snprintf(app->loaded_font_family, sizeof(app->loaded_font_family), "%s", s->font_family);
		app->font_state_ready = 1;
		if (font != R_INVALID_ID) {
			Rtheme_set_font(font);
			app->font_overrides_look = 1;
		} else if (app->font_overrides_look) {
			/* back to the look's own font */
			Rlook_set(dark ? R_LOOK_NATIVE_DARK : R_LOOK_NATIVE_LIGHT);
			app_apply_look_colors(dark);
			app->look_applied = 1;
			app->applied_dark = dark;
			app->font_overrides_look = 0;
		}
	} else if (need_look && app->active_font != R_INVALID_ID) {
		/* Rlook_set reset the theme font: apply the chosen font again */
		Rtheme_set_font(app->active_font);
	}
	{
		float extra;
		if (s->ui_scale >= 50) {
			extra = (float)s->ui_scale / 100.0f;
		} else {
			if (!app->auto_extra_scale_ready) {
				app->auto_extra_scale = app_auto_extra_scale();
				app->auto_extra_scale_ready = 1;
			}
			extra = app->auto_extra_scale;
		}
		Rset_ui_scale(extra);
	}
}

/* ---------------------------------------------------------------------------
 *  Settings (stage 6)
 * ------------------------------------------------------------------------- */

void app_apply_settings_to_doc(App* app, Document* doc) {
	Settings* s;
	int tab_size;
	if (!app || !doc || !bridge_is_valid(&doc->bridge)) return;
	s = &app->settings;
	/* D-004: spaces mode uses indent_width for Tab and indentation; tabs mode uses tab_width. */
	tab_size = s->indent_type == 1 ? s->tab_width : s->indent_width;
	bridge_set_tab_size(&doc->bridge, tab_size);
	bridge_set_tab_inserts_spaces(&doc->bridge, s->indent_type == 0 ? 1 : 0);
	bridge_set_line_numbers(&doc->bridge, s->line_numbers);
	bridge_set_word_wrap(&doc->bridge, s->word_wrap);
	/* Auto completion is removed: no proposals while typing and no Ctrl+Space popup. */
	bridge_set_completion(&doc->bridge, 0);
	{
		Rid editor_font = app->active_font != R_INVALID_ID ? app->active_font : Rfont_get_monospace();
		float font_size = s->font_size > 0 ? (float)s->font_size : 0.0f;
		bridge_set_font(&doc->bridge, editor_font, font_size);
	}
}

int app_set_window_mode(App* app, int mode) {
	int i;
	if (!app) return 0;
	if (mode != WINDOW_MODE_SINGLE) mode = WINDOW_MODE_TABS;
	if (mode == app->window_mode) return 1;
	if (app->window == R_INVALID_ID || !Rwindow_is_valid(app->window)) {
		app->window_mode = mode;
		return 1;
	}
	if (mode == WINDOW_MODE_SINGLE) {
		Document* active;
		/* extra tabs are closed; modified ones need saving or closing by hand first */
		for (i = 0; i < app->doc_count; i++) {
			if (i == app->active) continue;
			if (app->docs[i] && app->docs[i]->modified) {
				app_set_status(app, "%s", i18n_get(app->lang, STR_MODE_SINGLE_NEED_SAVE));
				return 0;
			}
		}
		for (i = app->doc_count - 1; i >= 0; i--) {
			Document* doc;
			int j;
			if (i == app->active) continue;
			doc = app->docs[i];
			if (!doc) continue;
			if (doc->editor != R_INVALID_ID && Rwidget_is_valid(doc->editor)) Rwidget_destroy(doc->editor);
			free(doc);
			for (j = i; j + 1 < app->doc_count; j++) app->docs[j] = app->docs[j + 1];
			app->doc_count--;
			app->docs[app->doc_count] = NULL;
			if (i < app->active) app->active--;
		}
		if (app->doc_count == 0) app->active = -1;
		else if (app->active < 0 || app->active >= app->doc_count) app->active = 0;
		active = app_active_doc(app);
		if (active && active->editor != R_INVALID_ID && Rwidget_is_valid(active->editor)) {
			Rid parent = Rwidget_get_parent(active->editor);
			if (parent != R_INVALID_ID) Rwidget_remove_child(parent, active->editor);
		}
		if (app->tab_view != R_INVALID_ID && Rwidget_is_valid(app->tab_view)) Rwidget_destroy(app->tab_view);
		app->tab_view = R_INVALID_ID;
		app->single_host = Rwidget_create(R_WIDGET_VBOX);
		Rwidget_set_name(app->single_host, "single");
		Rslot_set_fill(app->single_host, 1.0f);
		if (app->content_slot != R_INVALID_ID && Rwidget_is_valid(app->content_slot)) Rwidget_add_child(app->content_slot, app->single_host);
		if (active && active->editor != R_INVALID_ID && Rwidget_is_valid(active->editor)) {
			Rslot_set_fill(active->editor, 1.0f);
			Rwidget_add_child(app->single_host, active->editor);
		}
		app->window_mode = WINDOW_MODE_SINGLE;
		if (active && !app->headless) Rwidget_focus(active->editor);
	} else {
		Document* active = app_active_doc(app);
		if (active && active->editor != R_INVALID_ID && Rwidget_is_valid(active->editor)) {
			Rid parent = Rwidget_get_parent(active->editor);
			if (parent != R_INVALID_ID) Rwidget_remove_child(parent, active->editor);
		}
		if (app->single_host != R_INVALID_ID && Rwidget_is_valid(app->single_host)) Rwidget_destroy(app->single_host);
		app->single_host = R_INVALID_ID;
		app->tab_view = Rwidget_create(R_WIDGET_TAB_VIEW);
		Rwidget_set_name(app->tab_view, "tabs");
		Rslot_set_fill(app->tab_view, 1.0f);
		Rtab_view_set_documents(app->tab_view, 1);
		Rtab_view_set_changed_callback(app->tab_view, app_on_tab_changed, app);
		Rtab_view_set_close_callback(app->tab_view, app_on_tab_close, app);
		if (app->content_slot != R_INVALID_ID && Rwidget_is_valid(app->content_slot)) Rwidget_add_child(app->content_slot, app->tab_view);
		for (i = 0; i < app->doc_count; i++) {
			Document* doc = app->docs[i];
			char title[APP_MAX_PATH + 16];
			const char* name;
			if (!doc) continue;
			name = doc->path[0] ? base_name(doc->path) : i18n_get(app->lang, STR_UNTITLED);
			snprintf(title, sizeof(title), "%s%s", name, doc->modified ? " *" : "");
			Rslot_set_fill(doc->editor, 0.0f);
			Rtab_view_add_tab(app->tab_view, title, doc->editor);
		}
		if (app->doc_count > 0) {
			if (app->active < 0 || app->active >= app->doc_count) app->active = 0;
			Rtab_view_set_active(app->tab_view, app->active);
			if (!app->headless && app->docs[app->active]) Rwidget_focus(app->docs[app->active]->editor);
		}
		app->window_mode = WINDOW_MODE_TABS;
	}
	app_update_title(app);
	app_refresh_status(app);
	return 1;
}

void app_apply_settings(App* app) {
	Settings* s;
	int i;
	if (!app) return;
	s = &app->settings;
	if (!app->headless && app->window != R_INVALID_ID && Rwindow_is_valid(app->window)) {
		int w = app_clamp_int(s->window_width, 400, 7680);
		int h = app_clamp_int(s->window_height, 300, 4320);
		if (w != app->applied_window_width || h != app->applied_window_height) {
			Rwindow_set_size(app->window, w, h);
			app->applied_window_width = w;
			app->applied_window_height = h;
		}
	}
	if (app->window != R_INVALID_ID && Rwindow_is_valid(app->window)) {
		int desired = s->window_mode == 1 ? WINDOW_MODE_SINGLE : WINDOW_MODE_TABS;
		if (desired != app->window_mode && !app_set_window_mode(app, desired)) s->window_mode = app->window_mode;
	} else {
		app->window_mode = s->window_mode == 1 ? WINDOW_MODE_SINGLE : WINDOW_MODE_TABS;
	}
	app->show_line_numbers = s->line_numbers;
	app->word_wrap = s->word_wrap;
	app->show_eol = s->show_eol;
	app->tab_width = s->tab_width;
	app->column_pad_short = s->column_pad_short;
	app->mmap_threshold = (size_t)s->mmap_threshold_mb * 1024u * 1024u;
	app->keymap = s->keymap;
	app_apply_look_and_fonts(app);
	app_apply_keymap(app);
	for (i = 0; i < app->doc_count; i++) app_apply_settings_to_doc(app, app->docs[i]);
	ui_sync_view_menu(app);
	app_refresh_status(app);
	if (app->font_load_failed) app_set_status(app, i18n_get(app->lang, STR_FONT_LOAD_FAILED_FMT), app->settings.font_family);
}

void app_load_settings(App* app) {
	SettingsLoadResult result;
	Settings probe;
	if (!app) return;
	/* First pass reads the language setting, then the file is loaded again so
	 * that warnings are formatted in the resolved language. */
	settings_load(&probe);
	app->lang = i18n_resolve_lang_env((LangSetting)probe.language);
	result = settings_load_lang(&app->settings, app->lang);
	app->config_load_result = (int)result;
	if (app->settings.warnings[0]) snprintf(app->config_warnings, sizeof(app->config_warnings), "%s", app->settings.warnings);
	else app->config_warnings[0] = '\0';
	app_apply_settings(app);
	i18n_apply_raven_locale(app->lang);
	if (result == SETTINGS_LOAD_CORRUPT) app_set_status(app, i18n_get(app->lang, STR_CONFIG_CORRUPT_FMT), app->config_warnings);
	else if (result == SETTINGS_LOAD_PARTIAL) app_set_status(app, i18n_get(app->lang, STR_CONFIG_PARTIAL_FMT), app->config_warnings);
}

int app_save_settings(App* app) {
	if (!app) return 0;
	app->settings.keymap = app->keymap;
	app->settings.line_numbers = app->show_line_numbers;
	app->settings.word_wrap = app->word_wrap;
	app->settings.show_eol = app->show_eol;
	app->settings.tab_width = app->tab_width;
	app->settings.column_pad_short = app->column_pad_short;
	app->settings.mmap_threshold_mb = (int)(app->mmap_threshold / (1024u * 1024u));
	return settings_save(&app->settings);
}

/* ---------------------------------------------------------------------------
 *  Keymap (stage 5)
 * ------------------------------------------------------------------------- */

void app_register_menu_item(App* app, const char* action_id, Rid item) {
	int index;
	if (!app || !action_id) return;
	index = keymap_find_action(action_id);
	if (index >= 0 && index < KEYMAP_MAX_ACTIONS) app->menu_items[index] = item;
}

void app_action_handler(Rid sender, const char* action, void* user_data) {
	App* app = (App*)user_data;
	if (!app || !action) return;
	if (strcmp(action, "view.line_numbers") == 0 || strcmp(action, "view.word_wrap") == 0 || strcmp(action, "view.eol") == 0) {
		if (sender != R_INVALID_ID && Rwidget_is_valid(sender) && Rwidget_get_type(sender) == R_WIDGET_MENU_ITEM) {
			int checked = Rmenu_item_is_checked(sender);
			if (strcmp(action, "view.line_numbers") == 0) app_set_line_numbers(app, checked);
			else if (strcmp(action, "view.word_wrap") == 0) app_set_word_wrap(app, checked);
			else app_set_show_eol(app, checked);
			return;
		}
	}
	app_action(app, action);
}

void app_bind_actions(App* app) {
	static const char* const extra_actions[] = { "view.line_numbers", "view.word_wrap", "view.eol", "help.about", "app.settings", "edit.find_files" };
	int i, count = keymap_action_count();
	size_t k;
	if (!app) return;
	for (i = 0; i < count; i++) {
		const KeyActionDef* def = &keymap_action_defs(NULL)[i];
		if (def->fixed) continue;
		Raction_bind(def->id, app_action_handler, app);
	}
	for (k = 0; k < sizeof(extra_actions) / sizeof(extra_actions[0]); k++) Raction_bind(extra_actions[k], app_action_handler, app);
}

void app_apply_keymap(App* app) {
	int i, count;
	if (!app) return;
	if (app->window != R_INVALID_ID && Rwindow_is_valid(app->window)) {
		for (i = 0; i < app->registered_count; i++) {
			if (app->registered[i].key != R_KEY_UNKNOWN)
				Rwindow_unregister_shortcut(app->window, app->registered[i].key, app->registered[i].mods);
		}
	}
	app->registered_count = 0;
	count = keymap_action_count();
	for (i = 0; i < count; i++) {
		const KeyActionDef* def = &keymap_action_defs(NULL)[i];
		KeyChord chord = app->keymap.chords[i];
		char text[64];
		Rid item = (i < KEYMAP_MAX_ACTIONS) ? app->menu_items[i] : R_INVALID_ID;
		if (def->fixed) continue;
		if (chord.key != R_KEY_UNKNOWN) {
			keymap_chord_to_string(chord, text, sizeof(text));
			if (app->window != R_INVALID_ID && Rwindow_is_valid(app->window)) {
				Rwindow_register_shortcut(app->window, chord.key, chord.mods, def->id);
				app->registered[app->registered_count].key = chord.key;
				app->registered[app->registered_count].mods = chord.mods;
				app->registered_count++;
			}
		} else {
			text[0] = '\0';
		}
		if (item != R_INVALID_ID && Rwidget_is_valid(item)) Rmenu_item_set_shortcut_text(item, text);
	}
	{
		static const char* const context_actions[8] = {
			"edit.undo", "edit.redo", "edit.cut", "edit.copy", "edit.paste", "edit.select_all", "edit.find", "edit.replace"
		};
		for (i = 0; i < 8; i++) {
			Rid citem = app->context_items[i];
			int ai = keymap_find_action(context_actions[i]);
			char ctext[64];
			ctext[0] = '\0';
			if (ai >= 0 && ai < KEYMAP_MAX_ACTIONS && app->keymap.chords[ai].key != R_KEY_UNKNOWN)
				keymap_chord_to_string(app->keymap.chords[ai], ctext, sizeof(ctext));
			if (citem != R_INVALID_ID && Rwidget_is_valid(citem)) Rmenu_item_set_shortcut_text(citem, ctext);
		}
	}
}

KeymapStatus app_rebind_action(App* app, const char* action_id, const char* chord_text, char* detail, size_t detail_cap) {
	KeymapStatus status;
	if (!app) return KEYMAP_ERR_UNKNOWN_ACTION;
	status = keymap_apply_kv_lang(&app->keymap, action_id, chord_text, detail, detail_cap, app->lang);
	if (status == KEYMAP_OK) {
		app->settings.keymap = app->keymap;
		app_apply_keymap(app);
	}
	return status;
}

void app_reset_keymap(App* app) {
	if (!app) return;
	keymap_reset_all(&app->keymap);
	app->settings.keymap = app->keymap;
	app_apply_keymap(app);
}

/* ---------------------------------------------------------------------------
 *  Actions
 * ------------------------------------------------------------------------- */

static int can_quit(App* app) {
	int i;
	for (i = 0; i < app->doc_count; i++) {
		if (!can_discard_document(app, app->docs[i])) return 0;
	}
	return 1;
}

void app_action(App* app, const char* action) {
	Document* doc = app_active_doc(app);
	if (!app || !action) return;
	if (strcmp(action, "file.new") == 0) {
		if (app->window_mode == WINDOW_MODE_SINGLE && app->doc_count > 0) {
			if (!can_discard_document(app, app_active_doc(app))) return;
			app_remove_active_doc(app);
		}
		app_new_tab(app, NULL);
		app_set_status(app, "%s", i18n_get(app->lang, STR_NEW_TEXT));
	} else if (strcmp(action, "file.open") == 0) {
		RFileDialogDesc desc;
		const char* chosen;
		if (app->headless) return;
		memset(&desc, 0, sizeof(desc));
		desc.parent = app->window;
		desc.title = i18n_get(app->lang, STR_OPEN_DIALOG_TITLE);
		chosen = Rfile_dialog_open(&desc);
		if (chosen) app_open_path(app, chosen);
	} else if (strcmp(action, "file.save") == 0) {
		app_save_document(app, doc, 0, NULL);
	} else if (strcmp(action, "file.save_as") == 0) {
		app_save_document(app, doc, 1, NULL);
	} else if (strcmp(action, "file.close") == 0) {
		app_close_doc(app, app->active);
	} else if (strcmp(action, "file.quit") == 0) {
		if (can_quit(app)) {
			app_save_window_size(app);
			Rquit(0);
		}
	} else if (strcmp(action, "edit.undo") == 0) {
		if (doc) {
			if (app->column.active) app_column_exit(app);
			bridge_undo(&doc->bridge);
		}
	} else if (strcmp(action, "edit.redo") == 0) {
		if (doc) {
			if (app->column.active) app_column_exit(app);
			bridge_redo(&doc->bridge);
		}
	} else if (strcmp(action, "edit.select_all") == 0) {
		if (doc) {
			if (app->column.active) app_column_exit(app);
			bridge_select_all(&doc->bridge);
		}
	} else if (strcmp(action, "edit.copy") == 0) {
		if (doc && app->column.active) {
			app_column_copy(app, 0);
		} else if (doc) {
			char* selected = bridge_get_selected_text_copy(&doc->bridge);
			if (selected && selected[0]) Rclipboard_set_text(selected);
			free(selected);
		}
	} else if (strcmp(action, "edit.cut") == 0) {
		if (doc && app->column.active) {
			app_column_copy(app, 1);
		} else if (doc) {
			char* selected = bridge_get_selected_text_copy(&doc->bridge);
			if (selected && selected[0]) {
				Rclipboard_set_text(selected);
				bridge_delete_selection(&doc->bridge);
			}
			free(selected);
		}
	} else if (strcmp(action, "edit.paste") == 0) {
		if (doc && app->column.active) {
			app_column_paste(app);
		} else if (doc) {
			const char* clip = Rclipboard_get_text();
			if (clip && clip[0]) bridge_insert(&doc->bridge, clip);
		}
	} else if (strcmp(action, "edit.find") == 0) {
		if (doc) {
			if (app->column.active) app_column_exit(app);
			bridge_show_find(&doc->bridge, 0);
		}
	} else if (strcmp(action, "edit.replace") == 0) {
		if (doc) {
			if (app->column.active) app_column_exit(app);
			bridge_show_find(&doc->bridge, 1);
		}
	} else if (strcmp(action, "edit.goto_line") == 0) {
		if (doc) ui_open_goto_dialog(app);
	} else if (strcmp(action, "view.line_numbers") == 0) {
		app_set_line_numbers(app, !app->show_line_numbers);
		app_set_status(app, i18n_get(app->lang, STR_LINE_NUMBERS_FMT),
			i18n_get(app->lang, app->show_line_numbers ? STR_ON : STR_OFF));
	} else if (strcmp(action, "view.word_wrap") == 0) {
		app_set_word_wrap(app, !app->word_wrap);
		app_set_status(app, i18n_get(app->lang, STR_WORD_WRAP_FMT),
			i18n_get(app->lang, app->word_wrap ? STR_ON : STR_OFF));
	} else if (strcmp(action, "view.eol") == 0) {
		app_set_show_eol(app, !app->show_eol);
	} else if (strcmp(action, "view.next_tab") == 0) {
		if (app->doc_count > 1) app_activate_index(app, (app->active + 1) % app->doc_count);
	} else if (strcmp(action, "view.prev_tab") == 0) {
		if (app->doc_count > 1) app_activate_index(app, (app->active - 1 + app->doc_count) % app->doc_count);
	} else if (strcmp(action, "app.settings") == 0) {
		if (!app->headless) ui_open_settings_dialog(app);
	} else if (strcmp(action, "edit.find_files") == 0) {
		if (!app->headless) ui_open_find_files_dialog(app);
	} else if (strcmp(action, "help.about") == 0) {
		if (!app->headless) ui_open_about_dialog(app);
	} else if (strncmp(action, "line.", 5) == 0) {
		app_line_action(app, action);
	}
}

/* ---------------------------------------------------------------------------
 *  Callbacks
 * ------------------------------------------------------------------------- */

void app_on_tab_changed(Rid tab_view, int index, void* user_data) {
	App* app = (App*)user_data;
	Document* doc;
	(void)tab_view;
	if (!app) return;
	if (index >= 0 && index < app->doc_count) app->active = index;
	if (app->doc_count == 0) {
		app->active = -1;
		app->new_tab_pending = 1;
	}
	doc = app_active_doc(app);
	if (doc && !app->headless) Rwidget_focus(doc->editor);
	app_update_title(app);
	app_refresh_status(app);
}

int app_on_tab_close(Rid tab_view, int index, Rid content, void* user_data) {
	App* app = (App*)user_data;
	Document* doc;
	int i, old_active;
	(void)tab_view;
	(void)index;
	if (!app) return R_FALSE;
	doc = app_doc_by_editor(app, content);
	if (!doc) return R_TRUE;
	if (!can_discard_document(app, doc)) return R_FALSE;
	for (i = 0; i < app->doc_count; i++) {
		if (app->docs[i] == doc) break;
	}
	if (i >= app->doc_count) return R_TRUE;
	old_active = app->active;
	if (i == old_active) app_column_exit(app);
	free(doc);
	for (; i + 1 < app->doc_count; i++) app->docs[i] = app->docs[i + 1];
	app->doc_count--;
	app->docs[app->doc_count] = NULL;
	if (app->doc_count == 0) {
		app->active = -1;
		app->new_tab_pending = 1;
	} else if (i < old_active) {
		app->active = old_active - 1;
	} else if (i == old_active) {
		app->active = i < app->doc_count ? i : app->doc_count - 1;
	} else {
		app->active = old_active;
	}
	return R_TRUE;
}

void app_on_editor_changed(Rid editor, void* user_data) {
	App* app = (App*)user_data;
	Document* doc;
	if (!app || app->loading) return;
	doc = app_doc_by_editor(app, editor);
	if (!doc) return;
	if (!doc->modified) {
		doc->modified = 1;
		app_update_title(app);
	}
}

void app_on_frame(double delta_seconds, void* user_data) {
	App* app = (App*)user_data;
	Document* doc;
	EdPos cursor;
	(void)delta_seconds;
	if (!app) return;
	if (app->new_tab_pending) {
		app->new_tab_pending = 0;
	app->auto_extra_scale = 1.0f;
	app->auto_extra_scale_ready = 0;
	app->look_applied = 0;
	app->applied_dark = 0;
	app->font_overrides_look = 0;
	app->font_state_ready = 0;
	app->loaded_font_family[0] = '\0';
		if (app->doc_count == 0) {
			app_new_tab(app, NULL);
			app_update_title(app);
			app_refresh_status(app);
		}
	}
	doc = app_active_doc(app);
	if (!doc || !bridge_is_valid(&doc->bridge)) return;
	if (app->column_sync_pending && !app->column_dragging) {
		app->column_sync_pending = 0;
		app_column_sync_from_editor(app, doc);
	}
	cursor = bridge_get_cursor(&doc->bridge);
	if (cursor.line != app->last_line || cursor.col != app->last_col || app->active != app->last_doc) {
		app_refresh_status(app);
	}
}

int app_on_drop(Rid target, const RDropEvent* event, void* user_data) {
	App* app = (App*)user_data;
	int i;
	(void)target;
	if (!app || !event) return R_FALSE;
	/* accept while the pointer is over the window so the system shows a drop cursor */
	if (event->phase != R_DROP_DROPPED) return R_TRUE;
	if (event->path_count > 0 && event->paths) {
		for (i = 0; i < event->path_count; i++) {
			if (event->paths[i] && event->paths[i][0]) app_open_path(app, event->paths[i]);
		}
		return R_TRUE;
	}
	if (event->text && event->text[0]) {
		Document* doc = app_active_doc(app);
		if (!doc) doc = app_new_tab(app, NULL);
		if (doc) {
			if (app->column.active) app_column_exit(app);
			bridge_insert(&doc->bridge, event->text);
		}
		return R_TRUE;
	}
	return R_FALSE;
}

void app_on_window_resize(Rid window, int width, int height, void* user_data) {
	App* app = (App*)user_data;
	(void)window;
	if (!app || app->headless) return;
	width = app_clamp_int(width, 400, 7680);
	height = app_clamp_int(height, 300, 4320);
	if (app->settings.remember_window_size) {
		if (width != app->settings.window_width || height != app->settings.window_height) app->window_size_dirty = 1;
		app->settings.window_width = width;
		app->settings.window_height = height;
		app->applied_window_width = width;
		app->applied_window_height = height;
	}
}

int app_save_window_size(App* app) {
	int width = 0, height = 0;
	int changed = 0;
	if (!app || app->headless) return 0;
	if (!app->settings.remember_window_size) return 0;
	if (app->window == R_INVALID_ID || !Rwindow_is_valid(app->window)) return 0;
	Rwindow_get_size(app->window, &width, &height);
	if (width <= 0 || height <= 0) return 0;
	width = app_clamp_int(width, 400, 7680);
	height = app_clamp_int(height, 300, 4320);
	if (width != app->settings.window_width || height != app->settings.window_height) {
		app->settings.window_width = width;
		app->settings.window_height = height;
		changed = 1;
	}
	app->applied_window_width = width;
	app->applied_window_height = height;
	if (!changed && !app->window_size_dirty) return 1;
	if (!settings_save(&app->settings)) return 0;
	app->window_size_dirty = 0;
	return 1;
}

int app_on_window_close(Rid window, void* user_data) {
	App* app = (App*)user_data;
	(void)window;
	if (!app) return R_TRUE;
	if (!can_quit(app)) return R_FALSE;
	app_save_window_size(app);
	return R_TRUE;
}

int app_on_editor_event(Rid widget, const REvent* event, void* user_data) {
	App* app = (App*)user_data;
	Document* doc;
	int command, shift, alt;
	if (!app || !event) return R_FALSE;
	doc = app_doc_by_editor(app, widget);
	if (!doc) return R_FALSE;

	/* ---- mouse: Alt+left drag starts Raven's native column drag ---- */
	if (event->type == R_EVENT_MOUSE_DOWN || event->type == R_EVENT_MOUSE_MOVE || event->type == R_EVENT_MOUSE_UP) {
		alt = (event->modifiers & R_MOD_ALT) != 0;
		shift = (event->modifiers & R_MOD_SHIFT) != 0;
		if (event->type == R_EVENT_MOUSE_DOWN && event->button == R_MOUSE_LEFT) {
			if (alt && !shift) {
				/*
				 * Raven's native box select is Alt+Shift+drag. Add R_MOD_SHIFT to the
				 * event so the editor's handler (which runs right after this callback
				 * on the same mutable REvent, see src/widget/events.c) starts its
				 * native rectangle selection. Synced back into ColumnSelection after
				 * the mouse is released.
				 */
				REvent* mutable_event = (REvent*)event;
				mutable_event->modifiers |= R_MOD_SHIFT;
				app->column_dragging = 1;
				app->column_sync_pending = 0;
				return R_FALSE;
			}
			if (!alt && app->column.active) app_column_exit(app);
		} else if (event->type == R_EVENT_MOUSE_UP && app->column_dragging) {
			app->column_dragging = 0;
			app->column_sync_pending = 1;
			return R_FALSE;
		}
		return R_FALSE;
	}

	/* ---- text input in column mode: insert on every line of the rectangle ---- */
	if (event->type == R_EVENT_TEXT) {
		if (app->column.active && !bridge_is_find_shown(&doc->bridge)) {
			char utf8[5];
			int n = app_utf8_encode(event->codepoint, utf8);
			if (n > 0) {
				utf8[n] = '\0';
				app_column_insert_text(app, utf8);
			}
			return R_TRUE;
		}
		return R_FALSE;
	}

	if (event->type != R_EVENT_KEY_DOWN) return R_FALSE;
	command = (event->modifiers & (R_MOD_CTRL | R_MOD_SUPER)) != 0;
	shift = (event->modifiers & R_MOD_SHIFT) != 0;
	alt = (event->modifiers & R_MOD_ALT) != 0;

	/* Action bound to this chord (window scope), if any. */
	{
		KeyChord chord;
		const char* bound;
		chord.key = event->key;
		chord.mods = event->modifiers & (Ruint)(R_MOD_SHIFT | R_MOD_CTRL | R_MOD_ALT | R_MOD_SUPER);
		bound = keymap_action_for_chord(&app->keymap, chord);
		/* Go to line is taken before the editor, unless the find bar is open (there the key is "next match"). */
		if (bound && strcmp(bound, "edit.goto_line") == 0 && !bridge_is_find_shown(&doc->bridge)) {
			ui_open_goto_dialog(app);
			return R_TRUE;
		}
	}
	/* While the find bar is open the editor's keys belong to the find fields. */
	if (bridge_is_find_shown(&doc->bridge)) return R_FALSE;
	/* Auto completion is removed: swallow Ctrl+Space so Raven's manual popup never opens. */
	if (event->key == R_KEY_SPACE && command && !alt) return R_TRUE;

	/* Shift+Alt+arrows: extend the column rectangle (starts column mode if needed). */
	if (alt && shift && !command &&
		(event->key == R_KEY_UP || event->key == R_KEY_DOWN || event->key == R_KEY_LEFT || event->key == R_KEY_RIGHT)) {
		int dl = 0, dc = 0;
		if (event->key == R_KEY_UP) dl = -1;
		else if (event->key == R_KEY_DOWN) dl = 1;
		else if (event->key == R_KEY_LEFT) dc = -1;
		else if (event->key == R_KEY_RIGHT) dc = 1;
		app_column_extend_key(app, dl, dc);
		return R_TRUE;
	}

	/* Column mode keys (column selection is mutually exclusive with normal editing). */
	if (app->column.active) {
		if (event->key == R_KEY_ESCAPE) {
			app_column_exit(app);
			return R_TRUE;
		}
		if (event->key == R_KEY_BACKSPACE && !command && !alt) {
			app_column_delete(app, 1);
			return R_TRUE;
		}
		if (event->key == R_KEY_DELETE && !command && !alt) {
			app_column_delete(app, 0);
			return R_TRUE;
		}
		if (command && !alt && (event->key == R_KEY_C || event->key == R_KEY_X)) {
			app_column_copy(app, event->key == R_KEY_X ? 1 : 0);
			return R_TRUE;
		}
		if (command && !alt && event->key == R_KEY_V) {
			app_column_paste(app);
			return R_TRUE;
		}
		/* undo/redo and everything else leaves column mode and goes to the editor */
		if (command && !alt && (event->key == R_KEY_Z || event->key == R_KEY_Y)) {
			app_column_exit(app);
			return R_FALSE;
		}
		if (event->key == R_KEY_ENTER || event->key == R_KEY_KP_ENTER) {
			app_column_exit(app);
			if (!app->settings.auto_indent) {
				EdPos from, to, caret = bridge_get_cursor(&doc->bridge);
				if (bridge_get_selection(&doc->bridge, &from, &to)) bridge_replace_range(&doc->bridge, from, to, "\n");
				else bridge_replace_range(&doc->bridge, caret, caret, "\n");
				return R_TRUE;
			}
			return R_FALSE;
		}
		if (command && !alt && event->key == R_KEY_A) {
			app_column_exit(app);
			return R_FALSE;
		}
		if (!alt && (event->key == R_KEY_LEFT || event->key == R_KEY_RIGHT || event->key == R_KEY_UP || event->key == R_KEY_DOWN ||
			event->key == R_KEY_HOME || event->key == R_KEY_END || event->key == R_KEY_PAGE_UP || event->key == R_KEY_PAGE_DOWN ||
			event->key == R_KEY_TAB)) {
			app_column_exit(app);
			return R_FALSE;
		}
		/* modifier keys alone keep column mode (Shift+Alt+arrows build on it) */
		if (event->key == R_KEY_LEFT_SHIFT || event->key == R_KEY_RIGHT_SHIFT || event->key == R_KEY_LEFT_CTRL ||
			event->key == R_KEY_RIGHT_CTRL || event->key == R_KEY_LEFT_ALT || event->key == R_KEY_RIGHT_ALT ||
			event->key == R_KEY_LEFT_SUPER || event->key == R_KEY_RIGHT_SUPER) return R_FALSE;
		/* a plain printable key is handled by the text event that follows: stay in column mode */
		if (!command && !alt && event->key != R_KEY_UNKNOWN && (int)event->key < 256 && event->key != R_KEY_ESCAPE) return R_FALSE;
		/* any other command or special key leaves column mode: it may change the selection or the view */
		if (command || alt || event->key == R_KEY_UNKNOWN || (int)event->key >= 256) {
			KeyChord chord;
			const char* bound;
			chord.key = event->key;
			chord.mods = event->modifiers & (Ruint)(R_MOD_SHIFT | R_MOD_CTRL | R_MOD_ALT | R_MOD_SUPER);
			bound = keymap_action_for_chord(&app->keymap, chord);
			if (bound && strncmp(bound, "line.", 5) == 0) {
				app_column_exit(app);
				app_line_action(app, bound);
				return R_TRUE;
			}
			app_column_exit(app);
			return R_FALSE;
		}
	}

	/* Auto indent off: plain newline at the caret instead of Raven's indented Enter. */
	if (!app->settings.auto_indent && (event->key == R_KEY_ENTER || event->key == R_KEY_KP_ENTER) && !command && !alt) {
		EdPos from, to, caret = bridge_get_cursor(&doc->bridge);
		if (bridge_get_selection(&doc->bridge, &from, &to)) bridge_replace_range(&doc->bridge, from, to, "\n");
		else bridge_replace_range(&doc->bridge, caret, caret, "\n");
		return R_TRUE;
	}

	/* Line actions are taken before the editor's own key handling (the editor
	 * consumes Ctrl+D, Ctrl+/ and Alt+PageUp/Down itself). The chord comes from
	 * the keymap, so rebinding works here too. */
	{
		KeyChord chord;
		const char* bound;
		chord.key = event->key;
		chord.mods = event->modifiers & (Ruint)(R_MOD_SHIFT | R_MOD_CTRL | R_MOD_ALT | R_MOD_SUPER);
		bound = keymap_action_for_chord(&app->keymap, chord);
		if (bound && strncmp(bound, "line.", 5) == 0) {
			if (app->column.active) app_column_exit(app);
			app_line_action(app, bound);
			return R_TRUE;
		}
	}
	(void)shift;
	return R_FALSE;
}
