/*
 * keymap.h - action IDs and their keyboard shortcuts (pure, no Raven calls).
 *
 * Actions are identified by stable IDs ("file.new", "line.delete"...). The
 * keymap maps each action to a chord (key + modifiers). Defaults follow the
 * Geany-style table in the task; bindings can be changed at runtime, checked
 * for same-scope conflicts and system-reserved chords, serialized to the
 * config file and validated when loaded.
 */
#ifndef RAVEN_EDITOR_KEYMAP_H
#define RAVEN_EDITOR_KEYMAP_H

#include <Raven.h>
#include <stddef.h>
#include "i18n.h"

#define KEYMAP_MAX_ACTIONS 48

typedef struct KeyChord {
	RKey key;   /* R_KEY_UNKNOWN = unbound */
	Ruint mods; /* bitmask of RModifier */
} KeyChord;

typedef struct KeyActionDef {
	const char* id;
	const char* label;
	const char* scope; /* "window" (rebindable) or "column" (fixed) */
	KeyChord default_chord;
	int fixed; /* 1: displayed in settings but not rebindable by a single chord */
} KeyActionDef;

typedef enum KeymapStatus {
	KEYMAP_OK = 0,
	KEYMAP_ERR_UNKNOWN_ACTION,
	KEYMAP_ERR_INVALID_KEY,
	KEYMAP_ERR_RESERVED,
	KEYMAP_ERR_CONFLICT,
	KEYMAP_ERR_PARSE
} KeymapStatus;

typedef struct Keymap {
	KeyChord chords[KEYMAP_MAX_ACTIONS];
	int count;
} Keymap;

/* Static action table (includes fixed column-mode entries). */
const KeyActionDef* keymap_action_defs(int* out_count);
int keymap_action_count(void);
int keymap_find_action(const char* action_id); /* index or -1 */
const char* keymap_action_id(int index);
const char* keymap_action_label(int index);

void keymap_init_defaults(Keymap* km);
void keymap_reset_all(Keymap* km);
/* Rebinds one action. On failure the previous chord is kept. conflict_action
 * receives the conflicting action id (or NULL). */
KeymapStatus keymap_bind(Keymap* km, const char* action_id, KeyChord chord, char* conflict_action, size_t conflict_cap);
KeymapStatus keymap_reset_action(Keymap* km, const char* action_id);
KeyChord keymap_chord_for(const Keymap* km, const char* action_id);
/* Action bound to a chord in the "window" scope, or NULL. */
const char* keymap_action_for_chord(const Keymap* km, KeyChord chord);
/* System-reserved chords that can never be bound. */
int keymap_is_reserved(KeyChord chord);
/* True for chords Raven's text editor consumes before window shortcuts. */
int keymap_is_editor_native(KeyChord chord);

/* "Ctrl+Shift+S", "Alt+PageUp", "Ctrl+/" ...; returns buf. */
const char* keymap_chord_to_string(KeyChord chord, char* buf, size_t cap);
/* Parses "Ctrl+Shift+S"; "none"/"" means unbound (ok=1, key=UNKNOWN). */
KeyChord keymap_chord_from_string(const char* text, int* ok);

/* Validates the whole table (reserved chords, same-scope duplicates). Returns 1 when valid. */
int keymap_validate_all(const Keymap* km, char* err, size_t err_cap);

/* Serializes "action=chord" lines for every rebindable action. Returns bytes written. */
int keymap_serialize(const Keymap* km, char* out, size_t cap);
/* Applies one "action=chord" entry (validated). detail receives a message on error. */
KeymapStatus keymap_apply_kv(Keymap* km, const char* action_id, const char* chord_text, char* detail, size_t detail_cap);
/* Same, with detail messages in the given language. */
KeymapStatus keymap_apply_kv_lang(Keymap* km, const char* action_id, const char* chord_text, char* detail, size_t detail_cap, Lang lang);

#endif /* RAVEN_EDITOR_KEYMAP_H */
