/*
 * settings.h - editor settings, INI persistence and validation (no Raven calls).
 *
 * Config file:
 *   Linux:   $XDG_CONFIG_HOME/raven-editor/config.ini (else ~/.config/raven-editor/config.ini)
 *   Windows: %APPDATA%\raven-editor\config.ini
 * A missing file gives defaults; a syntactically broken file falls back to
 * defaults with a warning; invalid or unknown entries keep the default for
 * that entry and add a warning (partial load).
 */
#ifndef RAVEN_EDITOR_SETTINGS_H
#define RAVEN_EDITOR_SETTINGS_H

#include <stddef.h>
#include "keymap.h"
#include "i18n.h"
#include "encoding.h"

typedef struct Settings {
	/* editor */
	int indent_width;        /* 1..16, default 4 */
	int indent_type;         /* 0 = spaces, 1 = tabs */
	int tab_width;           /* 1..16, default 4 */
	int auto_indent;         /* default 1 */
	int word_wrap;           /* default 0 */
	int line_numbers;        /* default 1 */
	int indent_guides;       /* default 0 (persisted; no Raven API, see DECISIONS D-007) */
	int show_eol;            /* default 1 */
	int column_pad_short;    /* default 1 */
	int mmap_threshold_mb;   /* 0..4096, default 16 */
	int enable_mimalloc;     /* preference; effective only when built with ENABLE_MIMALLOC */
	int enable_stringzilla;  /* preference; effective only when built with ENABLE_STRINGZILLA */
	int language;            /* LangSetting: 0 auto, 1 zh, 2 en (default auto) */
	int theme;               /* 0 auto (follow system, default), 1 light, 2 dark */
	int encoding;            /* TextEncoding: 0 utf8 (default), 1 gbk, 2 ansi */
	char font_family[64];    /* font family or font file path; "" = default theme font */
	int font_size;           /* editor font size, 6..48, default 13 */
	int ui_scale;            /* extra UI scale percent: 0 = auto (system DPI only), 50..300 */
	int window_mode;         /* 0 = tabs (default), 1 = single window */
	int renderer;            /* 0 = software (default), 1 = Vulkan GPU */
	int remember_window_size; /* default 1: save current window size on close */
	int window_width;        /* 400..7680 logical units, default 1000 */
	int window_height;       /* 300..4320 logical units, default 660 */

	Keymap keymap;

	/* diagnostics from the last load */
	int loaded_from_file;
	int warning_count;
	char warnings[1024];
} Settings;

typedef enum SettingsLoadResult {
	SETTINGS_LOAD_OK = 0,
	SETTINGS_LOAD_MISSING,
	SETTINGS_LOAD_CORRUPT,
	SETTINGS_LOAD_PARTIAL
} SettingsLoadResult;

void settings_defaults(Settings* settings);
void settings_append_warning(Settings* settings, const char* fmt, ...);
int settings_config_path(char* out, size_t cap);
SettingsLoadResult settings_load_file(Settings* settings, const char* path);
SettingsLoadResult settings_load_file_lang(Settings* settings, const char* path, Lang lang);
SettingsLoadResult settings_load(Settings* settings);
SettingsLoadResult settings_load_lang(Settings* settings, Lang lang);
int settings_save_file(const Settings* settings, const char* path);
int settings_save(const Settings* settings);
/* Serializes the INI text (malloc'd, NUL terminated). Caller frees. */
char* settings_to_ini(const Settings* settings, size_t* out_length);

/* Pure helpers used by the UI and tests. Return 1 when accepted (value in range). */
int settings_parse_bool(const char* value, int* out);
int settings_set_int(Settings* settings, const char* key, const char* value);
int settings_set_bool(Settings* settings, const char* key, const char* value);

#endif /* RAVEN_EDITOR_SETTINGS_H */
