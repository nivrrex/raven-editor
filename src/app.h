/*
 * app.h - application state: documents (tabs), file actions and status.
 * All state lives in App; no mutable globals.
 */
#ifndef RAVEN_EDITOR_APP_H
#define RAVEN_EDITOR_APP_H

#include <Raven.h>
#include <stddef.h>
#include "editor_bridge.h"
#include "fileload.h"
#include "colmodel.h"
#include "keymap.h"
#include "settings.h"
#include "findfiles.h"
#include "encoding.h"

#define APP_MAX_PATH 1024
#define APP_MAX_DOCS 64

typedef enum WindowMode {
	WINDOW_MODE_TABS = 0,
	WINDOW_MODE_SINGLE = 1
} WindowMode;

typedef struct Document {
	Rid editor;
	EditorBridge bridge;
	char path[APP_MAX_PATH];
	int modified;
	char language[64];
	EolMode eol;
	TextEncoding encoding; /* encoding of the document on disk */
	int line_count_hint;
} Document;

typedef struct App {
	Rid window;
	Rid tab_view;
	Rid content_slot; /* holds tab_view or single_host */
	Rid single_host;  /* single-window mode: holds the active editor */
	int window_mode;  /* WindowMode: tabs (default) or single window */
	Rid menubar;
	Rid status;
	Rid position_label;
	Rid eol_label;
	Rid language_label;
	Rid encoding_label;
	Rid menu_line_numbers;
	Rid menu_word_wrap;
	Rid menu_eol;
	Rid goto_input;
	Rid settings_dialog; /* open settings dialog root, or R_INVALID_ID */
	Rid context_menu;    /* shared editor right-click menu */
	Rid context_items[8];
	int applied_window_width;
	int applied_window_height;
	int window_size_dirty;

	Document* docs[APP_MAX_DOCS];
	int doc_count;
	int active; /* index of the active document, or -1 */

	/* Set while the application itself changes an editor (suppresses modified flag). */
	int loading;
	int headless;

	/* View toggles (stage 1 defaults; later driven by settings). */
	int show_line_numbers;
	int word_wrap;
	int show_eol;

	/* File loading policy (default 16MB; test hooks allow forcing fallbacks). */
	size_t mmap_threshold;
	int force_heap;
	int force_mmap_fail;
	int last_load_fallback; /* FileLoadFallback of the last opened file, for status/tests */

	/* Column mode (stage 4). */
	ColumnSelection column;
	int tab_width;        /* visual tab width and column math (default 4) */
	int column_pad_short; /* pad short lines on insert/paste (default 1) */
	int column_dragging;  /* Alt+left drag in progress (native box select) */
	int column_sync_pending;

	/* Keymap (stage 5). */
	Keymap keymap;
	KeyChord registered[KEYMAP_MAX_ACTIONS];
	int registered_count;
	Rid menu_items[KEYMAP_MAX_ACTIONS];
	char config_warnings[1024];
	Settings settings;
	Lang lang;                /* UI language resolved at load time (restart to change) */
	int config_load_result;   /* SettingsLoadResult of the last load */
	Rid custom_font;          /* Rfont created from settings.font_family, or R_INVALID_ID */
	Rid active_font;          /* font chosen for the UI/editor (built-in or custom), or R_INVALID_ID */
	int font_load_failed;     /* 1 when the last apply could not load the requested font */
	int new_tab_pending;      /* the last tab was closed: open a fresh one on the next frame */
	float auto_extra_scale;   /* cached automatic extra scale (1.0 = none) */
	int auto_extra_scale_ready;
	int look_applied;         /* 1 once the look was applied to Raven */
	int applied_dark;         /* dark state of the applied look */
	int font_overrides_look;  /* 1 when a chosen font overrides the look font */
	int font_state_ready;     /* 1 once loaded_font_family matches the settings */
	char loaded_font_family[64];

	/* Cached cursor position for the status bar. */
	int last_line;
	int last_col;
	int last_doc;

	char message[256];
} App;

int app_init(App* app, int headless);
void app_shutdown(App* app);
/* Window size: resize callback keeps the in-memory setting, save writes it when remember is on. */
void app_on_window_resize(Rid window, int width, int height, void* user_data);
int app_save_window_size(App* app);
/* Switches between tabs and single-window mode (single mode closes unmodified extra tabs). Returns 1 on success. */
int app_set_window_mode(App* app, int mode);
Rid app_create_window(App* app);

Document* app_active_doc(App* app);
Document* app_doc_by_editor(App* app, Rid editor);
Document* app_new_tab(App* app, const char* title);
Document* app_open_path(App* app, const char* path);
int app_save_document(App* app, Document* doc, int save_as, const char* forced_path);
int app_close_doc(App* app, int index);
void app_goto_line(App* app, Document* doc, int line_1based);
void app_apply_view_options(App* app, Document* doc);
void app_set_line_numbers(App* app, int on);
void app_set_word_wrap(App* app, int on);
void app_set_show_eol(App* app, int on);
EolMode app_detect_eol(const char* text, size_t length);
char* app_text_to_crlf(const char* text, size_t length, size_t* out_length);

void app_set_status(App* app, const char* fmt, ...);
void app_update_title(App* app);
void app_refresh_status(App* app);

/* Actions: "file.new", "file.open", ... (bound to menu items and shortcuts). */
void app_action(App* app, const char* action);
/* Geany-style line actions: "line.delete", "line.duplicate", "line.move_up",
 * "line.move_down", "line.delete_to_eol", "line.delete_to_bol", "line.toggle_comment". */
void app_line_action(App* app, const char* action);
/* Line comment token for a document; *out_end is set for block-comment languages. NULL if none. */
const char* app_comment_token(Document* doc, const char** out_end);

/* Column mode (stage 4). */
int app_column_active(const App* app);
void app_column_exit(App* app);
/* Shift+Alt+arrow: begins column mode at the caret when inactive, then extends the rectangle. */
void app_column_extend_key(App* app, int delta_line, int delta_col);
void app_column_apply_visual(App* app, Document* doc);
void app_column_insert_text(App* app, const char* text);
void app_column_delete(App* app, int backspace);
int app_column_copy(App* app, int cut);
int app_column_paste(App* app);
void app_column_sync_from_editor(App* app, Document* doc);

/* Keymap (stage 5): registers window shortcuts and updates menu shortcut labels. */
void app_apply_keymap(App* app);
KeymapStatus app_rebind_action(App* app, const char* action_id, const char* chord_text, char* detail, size_t detail_cap);
void app_reset_keymap(App* app);
/* Settings (stage 6): load/save INI, apply to live state and editors. */
void app_load_settings(App* app);
int app_save_settings(App* app);
void app_apply_settings(App* app);
void app_apply_settings_to_doc(App* app, Document* doc);
/* 1 when the system (desktop) is in dark mode, 0 otherwise. */
int app_system_dark(void);
/* Resolves a font family or font file path to a readable file path; 1 on success. */
int app_resolve_font_path(const char* family, char* out, size_t cap);
/* Find in files (StringZilla optional pre-scan, stage 7). */
int app_find_in_files(App* app, const char* dir, const char* query, FindFilesResult* out);
/* Records a menu item for an action so app_apply_keymap can update its label. */
void app_register_menu_item(App* app, const char* action_id, Rid item);
/* Action system callback: bound for every action name (menu items and window shortcuts). */
void app_action_handler(Rid sender, const char* action, void* user_data);
void app_bind_actions(App* app);

/* Callbacks wired to Raven widgets. */
void app_on_tab_changed(Rid tab_view, int index, void* user_data);
int app_on_tab_close(Rid tab_view, int index, Rid content, void* user_data);
void app_on_editor_changed(Rid editor, void* user_data);
void app_on_frame(double delta_seconds, void* user_data);
int app_on_window_close(Rid window, void* user_data);
/* Drag and drop from other applications (files open in tabs, text is inserted). */
int app_on_drop(Rid target, const RDropEvent* event, void* user_data);
int app_on_editor_event(Rid widget, const REvent* event, void* user_data);

#endif /* RAVEN_EDITOR_APP_H */
