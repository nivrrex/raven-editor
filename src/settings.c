/*
 * settings.c - settings defaults, INI parsing/writing, validation.
 */
#define _POSIX_C_SOURCE 200809L

#include "settings.h"
#include "fileload.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif

void settings_defaults(Settings* s) {
	if (!s) return;
	memset(s, 0, sizeof(*s));
	s->indent_width = 4;
	s->indent_type = 0;
	s->tab_width = 4;
	s->auto_indent = 1;
	s->word_wrap = 0;
	s->line_numbers = 1;
	s->indent_guides = 0;
	s->show_eol = 1;
	s->column_pad_short = 1;
	s->mmap_threshold_mb = 16;
	s->enable_mimalloc = 0;
	s->enable_stringzilla = 0;
	s->language = 0;
	s->theme = 0;
	s->encoding = 0;
	s->font_family[0] = '\0';
	s->font_size = 13;
	s->ui_scale = 0;
	s->window_mode = 0;
	s->renderer = 0;
	s->remember_window_size = 1;
	s->window_width = 1000;
	s->window_height = 660;
	keymap_init_defaults(&s->keymap);
	s->loaded_from_file = 0;
	s->warning_count = 0;
	s->warnings[0] = '\0';
}

void settings_append_warning(Settings* s, const char* fmt, ...) {
	va_list args;
	size_t used;
	if (!s) return;
	s->warning_count++;
	used = strlen(s->warnings);
	if (used + 2 >= sizeof(s->warnings)) return;
	if (used) {
		s->warnings[used++] = '\n';
		s->warnings[used] = '\0';
	}
	va_start(args, fmt);
	vsnprintf(s->warnings + used, sizeof(s->warnings) - used, fmt, args);
	va_end(args);
}

int settings_config_path(char* out, size_t cap) {
	const char* base;
	if (!out || cap == 0) return 0;
#ifdef _WIN32
	base = getenv("APPDATA");
	if (base && base[0]) {
		if (snprintf(out, cap, "%s\\raven-editor\\config.ini", base) >= (int)cap) return 0;
		return 1;
	}
	if (snprintf(out, cap, "raven-editor\\config.ini") >= (int)cap) return 0;
	return 1;
#else
	base = getenv("XDG_CONFIG_HOME");
	if (base && base[0]) {
		if (snprintf(out, cap, "%s/raven-editor/config.ini", base) >= (int)cap) return 0;
		return 1;
	}
	base = getenv("HOME");
	if (base && base[0]) {
		if (snprintf(out, cap, "%s/.config/raven-editor/config.ini", base) >= (int)cap) return 0;
		return 1;
	}
	if (snprintf(out, cap, "/tmp/raven-editor/config.ini") >= (int)cap) return 0;
	return 1;
#endif
}

/* Creates the parent directory of a file path (single level of new dirs is
 * enough for our config path: mkdir -p style loop). */
static int ensure_parent_dir(const char* path) {
	char dir[1024];
	char* slash;
	if (!path) return 0;
	snprintf(dir, sizeof(dir), "%s", path);
	slash = strrchr(dir, '/');
#ifdef _WIN32
	{
		char* bslash = strrchr(dir, '\\');
		if (bslash && (!slash || bslash > slash)) slash = bslash;
	}
#endif
	if (!slash) return 1;
	*slash = '\0';
	if (!dir[0]) return 1;
	for (char* p = dir + 1; *p; p++) {
		if (*p == '/' || *p == '\\') {
			char saved = *p;
			*p = '\0';
#ifdef _WIN32
			_mkdir(dir);
#else
			mkdir(dir, 0700);
#endif
			*p = saved;
		}
	}
#ifdef _WIN32
	if (_mkdir(dir) != 0 && errno != EEXIST) return 0;
#else
	if (mkdir(dir, 0700) != 0 && errno != EEXIST) return 0;
#endif
	return 1;
}

int settings_parse_bool(const char* value, int* out) {
	if (!value || !out) return 0;
	if (strcmp(value, "1") == 0 || strcmp(value, "true") == 0 || strcmp(value, "yes") == 0 ||
		strcmp(value, "on") == 0 || strcmp(value, "TRUE") == 0 || strcmp(value, "True") == 0) {
		*out = 1;
		return 1;
	}
	if (strcmp(value, "0") == 0 || strcmp(value, "false") == 0 || strcmp(value, "no") == 0 ||
		strcmp(value, "off") == 0 || strcmp(value, "FALSE") == 0 || strcmp(value, "False") == 0) {
		*out = 0;
		return 1;
	}
	return 0;
}

static int parse_int_range(const char* value, int min, int max, int* out) {
	char* end = NULL;
	long v;
	if (!value || !value[0] || !out) return 0;
	errno = 0;
	v = strtol(value, &end, 10);
	if (errno != 0 || !end || *end != '\0') return 0;
	if (v < min || v > max) return 0;
	*out = (int)v;
	return 1;
}

int settings_set_int(Settings* s, const char* key, const char* value) {
	int v;
	if (!s || !key || !value) return 0;
	if (strcmp(key, "indent_width") == 0) {
		if (!parse_int_range(value, 1, 16, &v)) return 0;
		s->indent_width = v;
		return 1;
	}
	if (strcmp(key, "tab_width") == 0) {
		if (!parse_int_range(value, 1, 16, &v)) return 0;
		s->tab_width = v;
		return 1;
	}
	if (strcmp(key, "mmap_threshold_mb") == 0) {
		if (!parse_int_range(value, 0, 4096, &v)) return 0;
		s->mmap_threshold_mb = v;
		return 1;
	}
	if (strcmp(key, "indent_type") == 0) {
		if (strcmp(value, "spaces") == 0) { s->indent_type = 0; return 1; }
		if (strcmp(value, "tabs") == 0) { s->indent_type = 1; return 1; }
		return 0;
	}
	if (strcmp(key, "language") == 0) {
		LangSetting setting;
		if (!i18n_lang_setting_from_string(value, &setting)) return 0;
		s->language = (int)setting;
		return 1;
	}
	if (strcmp(key, "theme") == 0) {
		if (strcmp(value, "auto") == 0) { s->theme = 0; return 1; }
		if (strcmp(value, "light") == 0) { s->theme = 1; return 1; }
		if (strcmp(value, "dark") == 0) { s->theme = 2; return 1; }
		return 0;
	}
	if (strcmp(key, "font_size") == 0) {
		if (!parse_int_range(value, 6, 48, &v)) return 0;
		s->font_size = v;
		return 1;
	}
	if (strcmp(key, "ui_scale") == 0) {
		if (strcmp(value, "auto") == 0) { s->ui_scale = 0; return 1; }
		if (!parse_int_range(value, 50, 300, &v)) return 0;
		s->ui_scale = v;
		return 1;
	}
	if (strcmp(key, "window_mode") == 0) {
		if (strcmp(value, "tabs") == 0) { s->window_mode = 0; return 1; }
		if (strcmp(value, "single") == 0) { s->window_mode = 1; return 1; }
		return 0;
	}
	if (strcmp(key, "renderer") == 0) {
		if (strcmp(value, "software") == 0) { s->renderer = 0; return 1; }
		if (strcmp(value, "vulkan") == 0) { s->renderer = 1; return 1; }
		return 0;
	}
	if (strcmp(key, "window_width") == 0) {
		if (!parse_int_range(value, 400, 7680, &v)) return 0;
		s->window_width = v;
		return 1;
	}
	if (strcmp(key, "window_height") == 0) {
		if (!parse_int_range(value, 300, 4320, &v)) return 0;
		s->window_height = v;
		return 1;
	}
	if (strcmp(key, "encoding") == 0) {
		TextEncoding encoding;
		if (!encoding_from_string(value, &encoding)) return 0;
		s->encoding = (int)encoding;
		return 1;
	}
	return 0;
}

int settings_set_bool(Settings* s, const char* key, const char* value) {
	int v;
	if (!s || !key || !value) return 0;
	if (!settings_parse_bool(value, &v)) return 0;
	if (strcmp(key, "auto_indent") == 0) s->auto_indent = v;
	else if (strcmp(key, "word_wrap") == 0) s->word_wrap = v;
	else if (strcmp(key, "line_numbers") == 0) s->line_numbers = v;
	else if (strcmp(key, "indent_guides") == 0) s->indent_guides = v;
	else if (strcmp(key, "show_eol") == 0) s->show_eol = v;
	else if (strcmp(key, "column_pad_short") == 0) s->column_pad_short = v;
	else if (strcmp(key, "mimalloc") == 0) s->enable_mimalloc = v;
	else if (strcmp(key, "stringzilla") == 0) s->enable_stringzilla = v;
	else if (strcmp(key, "remember_window_size") == 0) s->remember_window_size = v;
	else return 0;
	return 1;
}

static int is_bool_key(const char* key) {
	return strcmp(key, "auto_indent") == 0 || strcmp(key, "word_wrap") == 0 || strcmp(key, "line_numbers") == 0 ||
		strcmp(key, "indent_guides") == 0 || strcmp(key, "show_eol") == 0 ||
		strcmp(key, "column_pad_short") == 0 || strcmp(key, "mimalloc") == 0 || strcmp(key, "stringzilla") == 0 || strcmp(key, "remember_window_size") == 0;
}

static int is_int_key(const char* key) {
	return strcmp(key, "indent_width") == 0 || strcmp(key, "tab_width") == 0 ||
		strcmp(key, "mmap_threshold_mb") == 0 ||
		strcmp(key, "indent_type") == 0 || strcmp(key, "language") == 0 ||
		strcmp(key, "theme") == 0 || strcmp(key, "encoding") == 0 || strcmp(key, "font_size") == 0 || strcmp(key, "ui_scale") == 0 || strcmp(key, "window_mode") == 0 || strcmp(key, "renderer") == 0 || strcmp(key, "window_width") == 0 || strcmp(key, "window_height") == 0;
}

static int is_string_key(const char* key) {
	return strcmp(key, "font_family") == 0;
}

static char* trim(char* text) {
	size_t len;
	while (*text && (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n')) text++;
	len = strlen(text);
	while (len > 0 && (text[len - 1] == ' ' || text[len - 1] == '\t' || text[len - 1] == '\r' || text[len - 1] == '\n')) {
		text[--len] = '\0';
	}
	return text;
}

SettingsLoadResult settings_load_file_lang(Settings* s, const char* path, Lang lang) {
	FILE* file;
	char* data = NULL;
	long size;
	char* cursor;
	int line_no = 0, section = -1; /* -1 none, 0 editor, 1 shortcuts, 2 unknown */
	int partial = 0;
	if (!s) return SETTINGS_LOAD_MISSING;
	settings_defaults(s);
	if (!path || !path[0]) return SETTINGS_LOAD_MISSING;
	file = fopen(path, "rb");
	if (!file) return SETTINGS_LOAD_MISSING;
	if (fseek(file, 0, SEEK_END) != 0) {
		fclose(file);
		return SETTINGS_LOAD_MISSING;
	}
	size = ftell(file);
	if (size < 0 || size > 4 * 1024 * 1024) {
		fclose(file);
		settings_append_warning(s, i18n_get(lang, STR_WARN_TOO_LARGE_FMT), path);
		return SETTINGS_LOAD_CORRUPT;
	}
	rewind(file);
	data = (char*)malloc((size_t)size + 1);
	if (!data) {
		fclose(file);
		settings_append_warning(s, i18n_get(lang, STR_WARN_OOM_FMT), path);
		return SETTINGS_LOAD_CORRUPT;
	}
	if (size > 0 && fread(data, 1, (size_t)size, file) != (size_t)size) {
		free(data);
		fclose(file);
		settings_append_warning(s, i18n_get(lang, STR_WARN_READ_FAIL_FMT), path);
		return SETTINGS_LOAD_CORRUPT;
	}
	data[size] = '\0';
	fclose(file);
	if (memchr(data, '\0', (size_t)size) != NULL) {
		free(data);
		settings_append_warning(s, i18n_get(lang, STR_WARN_CORRUPT_BINARY_FMT), path);
		return SETTINGS_LOAD_CORRUPT;
	}

	cursor = data;
	while (cursor && *cursor) {
		char* line = cursor;
		char* newline = strchr(cursor, '\n');
		char* eq;
		char* key;
		char* value;
		if (newline) {
			*newline = '\0';
			cursor = newline + 1;
		} else {
			cursor = NULL;
		}
		line_no++;
		line = trim(line);
		if (!line[0] || line[0] == ';' || line[0] == '#') continue;
		if (line[0] == '[') {
			size_t len = strlen(line);
			if (len < 3 || line[len - 1] != ']') {
				settings_defaults(s);
				settings_append_warning(s, i18n_get(lang, STR_WARN_CORRUPT_SECTION_FMT), line_no);
				free(data);
				return SETTINGS_LOAD_CORRUPT;
			}
			line[len - 1] = '\0';
			if (strcmp(line + 1, "editor") == 0) section = 0;
			else if (strcmp(line + 1, "shortcuts") == 0) section = 1;
			else {
				section = 2;
				settings_append_warning(s, i18n_get(lang, STR_WARN_UNKNOWN_SECTION_FMT), line_no, line + 1);
				partial = 1;
			}
			continue;
		}
		eq = strchr(line, '=');
		if (!eq || section < 0) {
			settings_defaults(s);
			settings_append_warning(s, i18n_get(lang, STR_WARN_CORRUPT_KV_FMT), line_no);
			free(data);
			return SETTINGS_LOAD_CORRUPT;
		}
		*eq = '\0';
		key = trim(line);
		value = trim(eq + 1);
		if (section == 2) continue;
		if (section == 0) {
			int ok;
			/* auto completion was removed: old keys are ignored silently */
			if (strcmp(key, "completion_auto") == 0 || strcmp(key, "completion_delay_ms") == 0) continue;
			if (is_string_key(key)) {
				snprintf(s->font_family, sizeof(s->font_family), "%s", value);
				continue;
			}
			if (is_bool_key(key)) ok = settings_set_bool(s, key, value);
			else if (is_int_key(key)) ok = settings_set_int(s, key, value);
			else {
				settings_append_warning(s, i18n_get(lang, STR_WARN_UNKNOWN_KEY_FMT), line_no, key);
				partial = 1;
				continue;
			}
			if (!ok) {
				settings_append_warning(s, i18n_get(lang, STR_WARN_INVALID_VALUE_FMT), line_no, key, value);
				partial = 1;
				/* restore this key's default */
				{
					Settings fresh;
					settings_defaults(&fresh);
					if (strcmp(key, "indent_width") == 0) s->indent_width = fresh.indent_width;
					else if (strcmp(key, "tab_width") == 0) s->tab_width = fresh.tab_width;
					else if (strcmp(key, "mmap_threshold_mb") == 0) s->mmap_threshold_mb = fresh.mmap_threshold_mb;
					else if (strcmp(key, "indent_type") == 0) s->indent_type = fresh.indent_type;
					else if (strcmp(key, "auto_indent") == 0) s->auto_indent = fresh.auto_indent;
					else if (strcmp(key, "word_wrap") == 0) s->word_wrap = fresh.word_wrap;
					else if (strcmp(key, "line_numbers") == 0) s->line_numbers = fresh.line_numbers;
					else if (strcmp(key, "indent_guides") == 0) s->indent_guides = fresh.indent_guides;
					else if (strcmp(key, "show_eol") == 0) s->show_eol = fresh.show_eol;
					else if (strcmp(key, "column_pad_short") == 0) s->column_pad_short = fresh.column_pad_short;
					else if (strcmp(key, "mimalloc") == 0) s->enable_mimalloc = fresh.enable_mimalloc;
					else if (strcmp(key, "stringzilla") == 0) s->enable_stringzilla = fresh.enable_stringzilla;
					else if (strcmp(key, "language") == 0) s->language = fresh.language;
					else if (strcmp(key, "theme") == 0) s->theme = fresh.theme;
					else if (strcmp(key, "encoding") == 0) s->encoding = fresh.encoding;
					else if (strcmp(key, "font_size") == 0) s->font_size = fresh.font_size;
					else if (strcmp(key, "ui_scale") == 0) s->ui_scale = fresh.ui_scale;
					else if (strcmp(key, "window_mode") == 0) s->window_mode = fresh.window_mode;
					else if (strcmp(key, "renderer") == 0) s->renderer = fresh.renderer;
					else if (strcmp(key, "remember_window_size") == 0) s->remember_window_size = fresh.remember_window_size;
					else if (strcmp(key, "window_width") == 0) s->window_width = fresh.window_width;
					else if (strcmp(key, "window_height") == 0) s->window_height = fresh.window_height;
				}
			}
		} else if (section == 1) {
			char detail[160];
			/* the auto-completion action was removed: old shortcut entries are ignored silently */
			if (strcmp(key, "edit.complete") == 0) continue;
			KeymapStatus status = keymap_apply_kv_lang(&s->keymap, key, value, detail, sizeof(detail), lang);
			if (status != KEYMAP_OK) {
				settings_append_warning(s, i18n_get(lang, STR_WARN_SHORTCUT_IGNORED_FMT), line_no, detail[0] ? detail : key);
				partial = 1;
			}
		}
	}
	free(data);
	s->loaded_from_file = 1;
	return partial ? SETTINGS_LOAD_PARTIAL : SETTINGS_LOAD_OK;
}

SettingsLoadResult settings_load_file(Settings* s, const char* path) {
	return settings_load_file_lang(s, path, LANG_EN);
}

SettingsLoadResult settings_load_lang(Settings* s, Lang lang) {
	char path[1024];
	if (!settings_config_path(path, sizeof(path))) {
		settings_defaults(s);
		settings_append_warning(s, i18n_get(lang, STR_WARN_CANNOT_PATH));
		return SETTINGS_LOAD_CORRUPT;
	}
	return settings_load_file_lang(s, path, lang);
}

SettingsLoadResult settings_load(Settings* s) {
	return settings_load_lang(s, LANG_EN);
}

char* settings_to_ini(const Settings* s, size_t* out_length) {
	char* out;
	char ui_scale_text[16];
	size_t cap = 4096 + 32 * KEYMAP_MAX_ACTIONS;
	size_t used = 0;
	int written;
	if (out_length) *out_length = 0;
	if (!s) return NULL;
	out = (char*)malloc(cap);
	if (!out) return NULL;
	if (s->ui_scale >= 50) snprintf(ui_scale_text, sizeof(ui_scale_text), "%d", s->ui_scale);
	else snprintf(ui_scale_text, sizeof(ui_scale_text), "auto");
	written = snprintf(out + used, cap - used,
		"; Raven Editor configuration\n"
		"[editor]\n"
		"language=%s\n"
		"theme=%s\n"
		"encoding=%s\n"
		"font_family=%s\n"
		"font_size=%d\n"
		"ui_scale=%s\n"
		"window_mode=%s\n"
		"renderer=%s\n"
		"remember_window_size=%s\n"
		"window_width=%d\n"
		"window_height=%d\n"
		"indent_width=%d\n"
		"indent_type=%s\n"
		"tab_width=%d\n"
		"auto_indent=%s\n"
		"word_wrap=%s\n"
		"line_numbers=%s\n"
		"indent_guides=%s\n"
		"show_eol=%s\n"
		"column_pad_short=%s\n"
		"mmap_threshold_mb=%d\n"
		"mimalloc=%s\n"
		"stringzilla=%s\n"
		"\n[shortcuts]\n",
		i18n_lang_setting_name((LangSetting)s->language),
		s->theme == 2 ? "dark" : (s->theme == 1 ? "light" : "auto"),
		encoding_setting_name((TextEncoding)s->encoding),
		s->font_family, s->font_size, ui_scale_text, s->window_mode == 1 ? "single" : "tabs",
		s->renderer == 1 ? "vulkan" : "software",
		s->remember_window_size ? "true" : "false", s->window_width, s->window_height,
		s->indent_width, s->indent_type ? "tabs" : "spaces", s->tab_width,
		s->auto_indent ? "true" : "false", s->word_wrap ? "true" : "false",
		s->line_numbers ? "true" : "false", s->indent_guides ? "true" : "false",
		s->show_eol ? "true" : "false", s->column_pad_short ? "true" : "false",
		s->mmap_threshold_mb, s->enable_mimalloc ? "true" : "false",
		s->enable_stringzilla ? "true" : "false");
	if (written < 0) {
		free(out);
		return NULL;
	}
	used += (size_t)written;
	written = keymap_serialize(&s->keymap, out + used, cap - used);
	if (written < 0) {
		free(out);
		return NULL;
	}
	used += (size_t)written;
	if (out_length) *out_length = used;
	return out;
}

int settings_save_file(const Settings* s, const char* path) {
	char* text;
	size_t length = 0;
	int ok;
	if (!s || !path || !path[0]) return 0;
	text = settings_to_ini(s, &length);
	if (!text) return 0;
	ensure_parent_dir(path);
	ok = fileload_save_atomic(path, text, length);
	free(text);
	return ok;
}

int settings_save(const Settings* s) {
	char path[1024];
	if (!settings_config_path(path, sizeof(path))) return 0;
	return settings_save_file(s, path);
}
