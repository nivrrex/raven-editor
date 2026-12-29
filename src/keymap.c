/*
 * keymap.c - action table, chord parsing/formatting, conflict detection, serialization.
 */
#include "keymap.h"

#include <stdio.h>
#include <string.h>

#define CTRL R_MOD_CTRL
#define SHIFT R_MOD_SHIFT
#define ALT R_MOD_ALT
#define SUPER R_MOD_SUPER

static const KeyActionDef g_actions[] = {
	/* File */
	{ "file.new", "New file", "window", { R_KEY_N, CTRL }, 0 },
	{ "file.open", "Open file...", "window", { R_KEY_O, CTRL }, 0 },
	{ "file.save", "Save", "window", { R_KEY_S, CTRL }, 0 },
	{ "file.save_as", "Save as...", "window", { R_KEY_S, CTRL | SHIFT }, 0 },
	{ "file.close", "Close tab", "window", { R_KEY_W, CTRL }, 0 },
	{ "file.quit", "Quit", "window", { R_KEY_Q, CTRL }, 0 },
	/* Edit */
	{ "edit.undo", "Undo", "window", { R_KEY_Z, CTRL }, 0 },
	{ "edit.redo", "Redo", "window", { R_KEY_Y, CTRL }, 0 },
	{ "edit.cut", "Cut", "window", { R_KEY_X, CTRL }, 0 },
	{ "edit.copy", "Copy", "window", { R_KEY_C, CTRL }, 0 },
	{ "edit.paste", "Paste", "window", { R_KEY_V, CTRL }, 0 },
	{ "edit.select_all", "Select all", "window", { R_KEY_A, CTRL }, 0 },
	/* Line editing */
	{ "line.delete", "Delete line", "window", { R_KEY_K, CTRL }, 0 },
	{ "line.duplicate", "Duplicate line", "window", { R_KEY_D, CTRL }, 0 },
	{ "line.move_up", "Move line up", "window", { R_KEY_PAGE_UP, ALT }, 0 },
	{ "line.move_down", "Move line down", "window", { R_KEY_PAGE_DOWN, ALT }, 0 },
	{ "line.delete_to_eol", "Delete to line end", "window", { R_KEY_DELETE, CTRL | SHIFT }, 0 },
	{ "line.delete_to_bol", "Delete to line start", "window", { R_KEY_BACKSPACE, CTRL | SHIFT }, 0 },
	{ "line.toggle_comment", "Toggle comment", "window", { R_KEY_SLASH, CTRL }, 0 },
	/* Search */
	{ "edit.find", "Find...", "window", { R_KEY_F, CTRL }, 0 },
	{ "edit.replace", "Replace...", "window", { R_KEY_H, CTRL }, 0 },
	{ "edit.goto_line", "Go to line...", "window", { R_KEY_G, CTRL }, 0 },
	/* Completion */
	/* Tabs */
	{ "view.next_tab", "Next tab", "window", { R_KEY_TAB, CTRL }, 0 },
	{ "view.prev_tab", "Previous tab", "window", { R_KEY_TAB, CTRL | SHIFT }, 0 },
	/* Column mode: fixed gestures (mouse / multi-key), shown in settings but not rebindable */
	{ "column.drag", "Column select (Alt+Left drag)", "column", { R_KEY_UNKNOWN, 0 }, 1 },
	{ "column.extend", "Extend column (Shift+Alt+Arrows)", "column", { R_KEY_UNKNOWN, 0 }, 1 },
	{ "column.exit", "Exit column mode (Esc)", "column", { R_KEY_UNKNOWN, 0 }, 1 },
	{ "column.clipboard", "Column copy/cut/paste (Ctrl+C/X/V)", "column", { R_KEY_UNKNOWN, 0 }, 1 }
};

#define ACTION_COUNT ((int)(sizeof(g_actions) / sizeof(g_actions[0])))

int keymap_action_count(void) {
	return ACTION_COUNT;
}

const KeyActionDef* keymap_action_defs(int* out_count) {
	if (out_count) *out_count = ACTION_COUNT;
	return g_actions;
}

int keymap_find_action(const char* action_id) {
	int i;
	if (!action_id) return -1;
	for (i = 0; i < ACTION_COUNT; i++) {
		if (strcmp(g_actions[i].id, action_id) == 0) return i;
	}
	return -1;
}

const char* keymap_action_id(int index) {
	if (index < 0 || index >= ACTION_COUNT) return NULL;
	return g_actions[index].id;
}

const char* keymap_action_label(int index) {
	if (index < 0 || index >= ACTION_COUNT) return NULL;
	return g_actions[index].label;
}

void keymap_init_defaults(Keymap* km) {
	int i;
	if (!km) return;
	km->count = ACTION_COUNT;
	for (i = 0; i < ACTION_COUNT; i++) km->chords[i] = g_actions[i].default_chord;
}

void keymap_reset_all(Keymap* km) {
	keymap_init_defaults(km);
}

/* ---------------------------------------------------------------------------
 *  Reserved chords
 * ------------------------------------------------------------------------- */

int keymap_is_reserved(KeyChord chord) {
	static const KeyChord reserved[] = {
		{ R_KEY_F4, ALT },
		{ R_KEY_TAB, ALT },
		{ R_KEY_TAB, ALT | SHIFT },
		{ R_KEY_TAB, SUPER },
		{ R_KEY_DELETE, CTRL | ALT },
		{ R_KEY_L, SUPER },
		{ R_KEY_L, SUPER | SHIFT },
		{ R_KEY_D, SUPER },
		{ R_KEY_PRINT_SCREEN, 0 },
		{ R_KEY_BACKSPACE, CTRL | ALT }
	};
	size_t i;
	for (i = 0; i < sizeof(reserved) / sizeof(reserved[0]); i++) {
		if (reserved[i].key == chord.key && reserved[i].mods == chord.mods) return 1;
	}
	return 0;
}

int keymap_is_editor_native(KeyChord chord) {
	/* Keys the Raven editor consumes before window shortcuts when focused. */
	static const KeyChord native[] = {
		{ R_KEY_C, CTRL }, { R_KEY_X, CTRL }, { R_KEY_V, CTRL }, { R_KEY_A, CTRL },
		{ R_KEY_Z, CTRL }, { R_KEY_Y, CTRL }, { R_KEY_F, CTRL }, { R_KEY_H, CTRL },
		{ R_KEY_G, CTRL }, { R_KEY_D, CTRL }, { R_KEY_SLASH, CTRL }, { R_KEY_SPACE, CTRL },
		{ R_KEY_L, CTRL | SHIFT }, { R_KEY_UP, CTRL | ALT }, { R_KEY_DOWN, CTRL | ALT },
		{ R_KEY_LEFT_BRACKET, CTRL | SHIFT }, { R_KEY_RIGHT_BRACKET, CTRL | SHIFT },
		{ R_KEY_F3, 0 }, { R_KEY_F3, SHIFT }
	};
	size_t i;
	for (i = 0; i < sizeof(native) / sizeof(native[0]); i++) {
		if (native[i].key == chord.key && native[i].mods == chord.mods) return 1;
	}
	return 0;
}

/* ---------------------------------------------------------------------------
 *  Bind / conflict detection
 * ------------------------------------------------------------------------- */

static int chords_equal(KeyChord a, KeyChord b) {
	return a.key == b.key && a.mods == b.mods;
}

static int chord_is_bound(KeyChord c) {
	return c.key != R_KEY_UNKNOWN;
}

KeymapStatus keymap_bind(Keymap* km, const char* action_id, KeyChord chord, char* conflict_action, size_t conflict_cap) {
	int index, i;
	if (conflict_action && conflict_cap) conflict_action[0] = '\0';
	if (!km || !action_id) return KEYMAP_ERR_UNKNOWN_ACTION;
	index = keymap_find_action(action_id);
	if (index < 0) return KEYMAP_ERR_UNKNOWN_ACTION;
	if (g_actions[index].fixed) return KEYMAP_ERR_UNKNOWN_ACTION;
	if (chord_is_bound(chord)) {
		if (chord.key < 0 || chord.key >= R_KEY_COUNT) return KEYMAP_ERR_INVALID_KEY;
		if (chord.mods & ~(Ruint)(R_MOD_SHIFT | R_MOD_CTRL | R_MOD_ALT | R_MOD_SUPER)) return KEYMAP_ERR_INVALID_KEY;
		if (keymap_is_reserved(chord)) return KEYMAP_ERR_RESERVED;
		for (i = 0; i < ACTION_COUNT; i++) {
			if (i == index || g_actions[i].fixed) continue;
			if (strcmp(g_actions[i].scope, g_actions[index].scope) != 0) continue;
			if (chords_equal(km->chords[i], chord)) {
				if (conflict_action && conflict_cap) snprintf(conflict_action, conflict_cap, "%s", g_actions[i].id);
				return KEYMAP_ERR_CONFLICT;
			}
		}
	}
	km->chords[index] = chord;
	return KEYMAP_OK;
}

KeymapStatus keymap_reset_action(Keymap* km, const char* action_id) {
	int index;
	if (!km || !action_id) return KEYMAP_ERR_UNKNOWN_ACTION;
	index = keymap_find_action(action_id);
	if (index < 0) return KEYMAP_ERR_UNKNOWN_ACTION;
	km->chords[index] = g_actions[index].default_chord;
	return KEYMAP_OK;
}

KeyChord keymap_chord_for(const Keymap* km, const char* action_id) {
	KeyChord none = { R_KEY_UNKNOWN, 0 };
	int index;
	if (!km || !action_id) return none;
	index = keymap_find_action(action_id);
	if (index < 0) return none;
	return km->chords[index];
}

const char* keymap_action_for_chord(const Keymap* km, KeyChord chord) {
	int i;
	if (!km || !chord_is_bound(chord)) return NULL;
	for (i = 0; i < ACTION_COUNT; i++) {
		if (g_actions[i].fixed) continue;
		if (strcmp(g_actions[i].scope, "window") != 0) continue;
		if (chords_equal(km->chords[i], chord)) return g_actions[i].id;
	}
	return NULL;
}

int keymap_validate_all(const Keymap* km, char* err, size_t err_cap) {
	int i, j;
	if (err && err_cap) err[0] = '\0';
	if (!km) return 0;
	for (i = 0; i < ACTION_COUNT; i++) {
		KeyChord c = km->chords[i];
		if (g_actions[i].fixed || !chord_is_bound(c)) continue;
		if (c.key < 0 || c.key >= R_KEY_COUNT) {
			if (err && err_cap) snprintf(err, err_cap, "invalid key for %s", g_actions[i].id);
			return 0;
		}
		if (keymap_is_reserved(c)) {
			if (err && err_cap) snprintf(err, err_cap, "%s uses reserved shortcut %s", g_actions[i].id,
				keymap_chord_to_string(c, (char[32]){0}, 32));
			return 0;
		}
		for (j = i + 1; j < ACTION_COUNT; j++) {
			if (g_actions[j].fixed || !chord_is_bound(km->chords[j])) continue;
			if (strcmp(g_actions[i].scope, g_actions[j].scope) != 0) continue;
			if (chords_equal(c, km->chords[j])) {
				if (err && err_cap) snprintf(err, err_cap, "conflict: %s and %s both use %s", g_actions[i].id, g_actions[j].id,
					keymap_chord_to_string(c, (char[32]){0}, 32));
				return 0;
			}
		}
	}
	return 1;
}

/* ---------------------------------------------------------------------------
 *  String formatting and parsing
 * ------------------------------------------------------------------------- */

static const char* key_name(RKey key) {
	switch (key) {
		case R_KEY_SPACE: return "Space";
		case R_KEY_APOSTROPHE: return "'";
		case R_KEY_COMMA: return ",";
		case R_KEY_MINUS: return "-";
		case R_KEY_PERIOD: return ".";
		case R_KEY_SLASH: return "/";
		case R_KEY_SEMICOLON: return ";";
		case R_KEY_EQUAL: return "=";
		case R_KEY_LEFT_BRACKET: return "[";
		case R_KEY_BACKSLASH: return "\\";
		case R_KEY_RIGHT_BRACKET: return "]";
		case R_KEY_GRAVE: return "`";
		case R_KEY_ESCAPE: return "Esc";
		case R_KEY_ENTER: return "Enter";
		case R_KEY_TAB: return "Tab";
		case R_KEY_BACKSPACE: return "Backspace";
		case R_KEY_INSERT: return "Insert";
		case R_KEY_DELETE: return "Delete";
		case R_KEY_RIGHT: return "Right";
		case R_KEY_LEFT: return "Left";
		case R_KEY_DOWN: return "Down";
		case R_KEY_UP: return "Up";
		case R_KEY_PAGE_UP: return "PageUp";
		case R_KEY_PAGE_DOWN: return "PageDown";
		case R_KEY_HOME: return "Home";
		case R_KEY_END: return "End";
		case R_KEY_CAPS_LOCK: return "CapsLock";
		case R_KEY_PRINT_SCREEN: return "PrintScreen";
		case R_KEY_PAUSE: return "Pause";
		case R_KEY_F1: return "F1"; case R_KEY_F2: return "F2"; case R_KEY_F3: return "F3"; case R_KEY_F4: return "F4";
		case R_KEY_F5: return "F5"; case R_KEY_F6: return "F6"; case R_KEY_F7: return "F7"; case R_KEY_F8: return "F8";
		case R_KEY_F9: return "F9"; case R_KEY_F10: return "F10"; case R_KEY_F11: return "F11"; case R_KEY_F12: return "F12";
		default: break;
	}
	if (key >= R_KEY_A && key <= R_KEY_Z) return NULL; /* handled by caller with a static letter table */
	if (key >= R_KEY_0 && key <= R_KEY_9) return NULL;
	return NULL;
}

static const char* letter_names[] = { "A","B","C","D","E","F","G","H","I","J","K","L","M","N","O","P","Q","R","S","T","U","V","W","X","Y","Z" };
static const char* digit_names[] = { "0","1","2","3","4","5","6","7","8","9" };

const char* keymap_chord_to_string(KeyChord chord, char* buf, size_t cap) {
	const char* name;
	size_t used = 0;
	if (!buf || cap == 0) return "";
	buf[0] = '\0';
	if (!chord_is_bound(chord)) {
		snprintf(buf, cap, "none");
		return buf;
	}
	if (chord.mods & R_MOD_CTRL) used += (size_t)snprintf(buf + used, used < cap ? cap - used : 0, "%s", used ? "+Ctrl" : "Ctrl");
	if (chord.mods & R_MOD_SHIFT) used += (size_t)snprintf(buf + used, used < cap ? cap - used : 0, "%s", used ? "+Shift" : "Shift");
	if (chord.mods & R_MOD_ALT) used += (size_t)snprintf(buf + used, used < cap ? cap - used : 0, "%s", used ? "+Alt" : "Alt");
	if (chord.mods & R_MOD_SUPER) used += (size_t)snprintf(buf + used, used < cap ? cap - used : 0, "%s", used ? "+Super" : "Super");
	if (chord.key >= R_KEY_A && chord.key <= R_KEY_Z) name = letter_names[chord.key - R_KEY_A];
	else if (chord.key >= R_KEY_0 && chord.key <= R_KEY_9) name = digit_names[chord.key - R_KEY_0];
	else name = key_name(chord.key);
	if (!name) name = "?";
	if (used) snprintf(buf + used, used < cap ? cap - used : 0, "+%s", name);
	else snprintf(buf, cap, "%s", name);
	return buf;
}

static int equals_nocase(const char* a, const char* b) {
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

static RKey parse_key_name(const char* text) {
	static const struct { const char* name; RKey key; } names[] = {
		{ "space", R_KEY_SPACE }, { "'", R_KEY_APOSTROPHE }, { ",", R_KEY_COMMA }, { "-", R_KEY_MINUS },
		{ ".", R_KEY_PERIOD }, { "/", R_KEY_SLASH }, { ";", R_KEY_SEMICOLON }, { "=", R_KEY_EQUAL },
		{ "[", R_KEY_LEFT_BRACKET }, { "\\", R_KEY_BACKSLASH }, { "]", R_KEY_RIGHT_BRACKET }, { "`", R_KEY_GRAVE },
		{ "esc", R_KEY_ESCAPE }, { "escape", R_KEY_ESCAPE }, { "enter", R_KEY_ENTER }, { "return", R_KEY_ENTER },
		{ "tab", R_KEY_TAB }, { "backspace", R_KEY_BACKSPACE }, { "insert", R_KEY_INSERT }, { "delete", R_KEY_DELETE },
		{ "del", R_KEY_DELETE }, { "right", R_KEY_RIGHT }, { "left", R_KEY_LEFT }, { "down", R_KEY_DOWN }, { "up", R_KEY_UP },
		{ "pageup", R_KEY_PAGE_UP }, { "page_up", R_KEY_PAGE_UP }, { "pagedown", R_KEY_PAGE_DOWN }, { "page_down", R_KEY_PAGE_DOWN },
		{ "home", R_KEY_HOME }, { "end", R_KEY_END }, { "printscreen", R_KEY_PRINT_SCREEN }, { "pause", R_KEY_PAUSE },
		{ "f1", R_KEY_F1 }, { "f2", R_KEY_F2 }, { "f3", R_KEY_F3 }, { "f4", R_KEY_F4 }, { "f5", R_KEY_F5 }, { "f6", R_KEY_F6 },
		{ "f7", R_KEY_F7 }, { "f8", R_KEY_F8 }, { "f9", R_KEY_F9 }, { "f10", R_KEY_F10 }, { "f11", R_KEY_F11 }, { "f12", R_KEY_F12 }
	};
	size_t i;
	if (!text || !text[0]) return R_KEY_UNKNOWN;
	if (text[1] == '\0') {
		char c = text[0];
		if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
		if (c >= 'A' && c <= 'Z') return (RKey)c;
		if (c >= '0' && c <= '9') return (RKey)c;
	}
	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		if (equals_nocase(text, names[i].name)) return names[i].key;
	}
	return R_KEY_UNKNOWN;
}

KeyChord keymap_chord_from_string(const char* text, int* ok) {
	KeyChord chord = { R_KEY_UNKNOWN, 0 };
	char buffer[128];
	char* parts[8];
	int count = 0, i;
	char* p;
	if (ok) *ok = 0;
	if (!text) return chord;
	while (*text == ' ' || *text == '\t') text++;
	if (!text[0] || equals_nocase(text, "none")) {
		if (ok) *ok = 1;
		return chord;
	}
	snprintf(buffer, sizeof(buffer), "%s", text);
	p = buffer;
	parts[count++] = p;
	for (; *p && count < 8; p++) {
		if (*p == '+') {
			*p = '\0';
			parts[count++] = p + 1;
		}
	}
	for (i = 0; i < count; i++) {
		const char* part = parts[i];
		if (i == count - 1) {
			RKey key = parse_key_name(part);
			if (key == R_KEY_UNKNOWN) return (KeyChord){ R_KEY_UNKNOWN, 0 };
			chord.key = key;
		} else if (equals_nocase(part, "ctrl") || equals_nocase(part, "control")) {
			chord.mods |= R_MOD_CTRL;
		} else if (equals_nocase(part, "shift")) {
			chord.mods |= R_MOD_SHIFT;
		} else if (equals_nocase(part, "alt") || equals_nocase(part, "option")) {
			chord.mods |= R_MOD_ALT;
		} else if (equals_nocase(part, "super") || equals_nocase(part, "cmd") || equals_nocase(part, "meta")) {
			chord.mods |= R_MOD_SUPER;
		} else {
			return (KeyChord){ R_KEY_UNKNOWN, 0 };
		}
	}
	if (chord.key == R_KEY_UNKNOWN) return (KeyChord){ R_KEY_UNKNOWN, 0 };
	if (ok) *ok = 1;
	return chord;
}

/* ---------------------------------------------------------------------------
 *  Serialization and loading
 * ------------------------------------------------------------------------- */

int keymap_serialize(const Keymap* km, char* out, size_t cap) {
	size_t used = 0;
	int i;
	if (!km || !out || cap == 0) return 0;
	out[0] = '\0';
	for (i = 0; i < ACTION_COUNT; i++) {
		char chord_text[64];
		int written;
		if (g_actions[i].fixed) continue;
		keymap_chord_to_string(km->chords[i], chord_text, sizeof(chord_text));
		written = snprintf(out + used, cap > used ? cap - used : 0, "%s=%s\n", g_actions[i].id, chord_text);
		if (written < 0) break;
		used += (size_t)written;
		if (used >= cap) {
			used = cap - 1;
			break;
		}
	}
	return (int)used;
}

KeymapStatus keymap_apply_kv_lang(Keymap* km, const char* action_id, const char* chord_text, char* detail, size_t detail_cap, Lang lang) {
	int index, ok = 0;
	KeyChord chord;
	char conflict[64];
	KeymapStatus status;
	if (detail && detail_cap) detail[0] = '\0';
	if (!km || !action_id) return KEYMAP_ERR_UNKNOWN_ACTION;
	index = keymap_find_action(action_id);
	if (index < 0) {
		if (detail && detail_cap) snprintf(detail, detail_cap, i18n_get(lang, STR_ERR_UNKNOWN_ACTION_FMT), action_id);
		return KEYMAP_ERR_UNKNOWN_ACTION;
	}
	if (g_actions[index].fixed) {
		if (detail && detail_cap) snprintf(detail, detail_cap, i18n_get(lang, STR_ERR_FIXED_FMT), action_id);
		return KEYMAP_ERR_UNKNOWN_ACTION;
	}
	chord = keymap_chord_from_string(chord_text, &ok);
	if (!ok) {
		if (detail && detail_cap) snprintf(detail, detail_cap, i18n_get(lang, STR_ERR_PARSE_FMT), action_id, chord_text ? chord_text : "");
		return KEYMAP_ERR_PARSE;
	}
	status = keymap_bind(km, action_id, chord, conflict, sizeof(conflict));
	if (status == KEYMAP_ERR_RESERVED) {
		if (detail && detail_cap) snprintf(detail, detail_cap, i18n_get(lang, STR_ERR_RESERVED_FMT), action_id, chord_text);
	} else if (status == KEYMAP_ERR_CONFLICT) {
		if (detail && detail_cap) snprintf(detail, detail_cap, i18n_get(lang, STR_ERR_CONFLICT_FMT), action_id, chord_text, conflict);
	} else if (status == KEYMAP_ERR_INVALID_KEY) {
		if (detail && detail_cap) snprintf(detail, detail_cap, i18n_get(lang, STR_ERR_INVALID_KEY_FMT), action_id, chord_text);
	}
	return status;
}

KeymapStatus keymap_apply_kv(Keymap* km, const char* action_id, const char* chord_text, char* detail, size_t detail_cap) {
	return keymap_apply_kv_lang(km, action_id, chord_text, detail, detail_cap, LANG_EN);
}
