/*
 * editor_bridge.h - EditorBridge: the only place the application talks to the
 * Raven text editor. Every editor operation goes through this layer so that
 * column operations, line actions and file loading share one tested surface.
 *
 * Positions are (line, column) with a 0-based line and a 0-based UTF-8 byte
 * column inside the line, as in Raven.
 */
#ifndef RAVEN_EDITOR_BRIDGE_H
#define RAVEN_EDITOR_BRIDGE_H

#include <Raven.h>
#include <stddef.h>

typedef struct EdPos {
	int line;
	int col;
} EdPos;

typedef struct EditorBridge {
	Rid editor; /* R_WIDGET_TEXT_EDITOR, or R_INVALID_ID when detached */
} EditorBridge;

/* One replacement of the range [from, to) by text (UTF-8, NUL terminated). */
typedef struct BridgeEdit {
	EdPos from;
	EdPos to;
	const char* text;
} BridgeEdit;

/* One line selection for multi-cursor / column mode. */
typedef struct BridgeLineSel {
	EdPos anchor;
	EdPos caret;
} BridgeLineSel;

void bridge_init(EditorBridge* b, Rid editor);
void bridge_detach(EditorBridge* b);
int bridge_is_valid(const EditorBridge* b);

/* ---- content ---- */
void bridge_set_text(EditorBridge* b, const char* text);
/* Returns a malloc'd copy of the whole text (lines separated by '\n'); caller frees with free(). */
char* bridge_get_text_copy(const EditorBridge* b, size_t* out_length);
int bridge_get_length(const EditorBridge* b);
int bridge_line_count(const EditorBridge* b);
/* Valid until the next edit. NULL when the line is out of range. */
const char* bridge_line(const EditorBridge* b, int line);
int bridge_line_length(const EditorBridge* b, int line);

/* ---- cursor and single selection ---- */
void bridge_set_cursor(EditorBridge* b, EdPos pos);
EdPos bridge_get_cursor(const EditorBridge* b);
/* Sets the main selection; extra cursors are cleared. */
void bridge_set_selection(EditorBridge* b, EdPos from, EdPos to);
/* Returns 0 when nothing is selected (from/to untouched). */
int bridge_get_selection(const EditorBridge* b, EdPos* from, EdPos* to);
void bridge_select_all(EditorBridge* b);
/* Returns a malloc'd copy of the selected text ("" when none); caller frees with free(). */
char* bridge_get_selected_text_copy(const EditorBridge* b);

/* ---- multi cursor ---- */
void bridge_clear_extra_cursors(EditorBridge* b);
int bridge_cursor_count(const EditorBridge* b);
/* Index in text order, 0-based; returns 0 when out of range. */
int bridge_get_cursor_at(const EditorBridge* b, int index, EdPos* caret, EdPos* anchor);
int bridge_main_cursor_index(const EditorBridge* b);
/*
 * Replaces all cursors by the given line selections. sels[main_index] becomes
 * the main cursor. Returns 0 on failure (no valid editor or count <= 0).
 */
int bridge_set_line_selections(EditorBridge* b, const BridgeLineSel* sels, int count, int main_index);

/* ---- visual columns ---- */
/* Visual column of a byte offset in a line (tabs advance to the next tab stop, UTF-8 code point = 1 column). */
int bridge_offset_to_visual(const char* line, int byte_offset, int tab_width);
/* Byte offset of a visual column, clamped to the end of the line. */
int bridge_visual_to_offset(const char* line, int visual_col, int tab_width);
/* Visual width of the whole line. */
int bridge_visual_width(const char* line, int tab_width);

/* ---- edits ---- */
/* Replaces [from, to) with text as one undo step (select + insert_text). */
void bridge_replace_range(EditorBridge* b, EdPos from, EdPos to, const char* text);
/*
 * Applies several disjoint edits (sorted, non-overlapping) as ONE undo step:
 * the span from the first edit's start to the last edit's end is rebuilt and
 * replaced by a single select + insert_text. Returns the number of edits
 * applied (0 when count <= 0 or the bridge is detached).
 */
int bridge_batch_replace(EditorBridge* b, const BridgeEdit* edits, int count);
/* Inserts at the current cursor(s), replacing any selection, as one undo step. */
void bridge_insert(EditorBridge* b, const char* text);
/* Deletes the current selection (or one character) as one undo step. */
void bridge_delete_selection(EditorBridge* b);
void bridge_undo(EditorBridge* b);
void bridge_redo(EditorBridge* b);
int bridge_can_undo(const EditorBridge* b);
int bridge_can_redo(const EditorBridge* b);
void bridge_scroll_to_line(EditorBridge* b, int line);

/* ---- search (Raven's own find engine; not replaced by StringZilla) ---- */
void bridge_set_search(EditorBridge* b, const char* query, Ruint flags);
int bridge_find_next(EditorBridge* b);
int bridge_find_previous(EditorBridge* b);
int bridge_get_match_count(const EditorBridge* b);
int bridge_replace(EditorBridge* b, const char* replacement);
int bridge_replace_all(EditorBridge* b, const char* replacement);
void bridge_show_find(EditorBridge* b, int replace);
void bridge_hide_find(EditorBridge* b);
int bridge_is_find_shown(const EditorBridge* b);

/* ---- options ---- */
void bridge_set_read_only(EditorBridge* b, int on);
void bridge_set_word_wrap(EditorBridge* b, int on);
void bridge_set_line_numbers(EditorBridge* b, int on);
void bridge_set_tab_size(EditorBridge* b, int spaces);
void bridge_set_tab_inserts_spaces(EditorBridge* b, int on);
void bridge_set_language(EditorBridge* b, const char* language);
void bridge_set_completion(EditorBridge* b, int on);
void bridge_set_placeholder(EditorBridge* b, const char* text);
/* Font of the editor text; R_INVALID_ID uses the theme font (fixed-width with a language). size 0 = theme size. */
void bridge_set_font(EditorBridge* b, Rid font, float size);

/* ---- callbacks ---- */
void bridge_set_changed_callback(EditorBridge* b, RTextEditorChangedCallback cb, void* user_data);
void bridge_set_event_callback(EditorBridge* b, RWidgetEventCallback cb, void* user_data);

/* ---- pure helpers (no Raven call; unit-testable) ---- */
/* Next tab stop after visual column `col`. */
int bridge_next_tab_stop(int col, int tab_width);

#endif /* RAVEN_EDITOR_BRIDGE_H */
