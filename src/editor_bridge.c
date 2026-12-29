/*
 * editor_bridge.c - EditorBridge implementation over Raven's Rtext_editor_*.
 */
#include "editor_bridge.h"

#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 *  Pure helpers
 * ------------------------------------------------------------------------- */

int bridge_next_tab_stop(int col, int tab_width) {
	if (tab_width < 1) tab_width = 1;
	if (col < 0) col = 0;
	return col + (tab_width - (col % tab_width));
}

/* Length in bytes of the UTF-8 sequence starting with byte c (1..4). */
static int utf8_seq_len(unsigned char c) {
	if (c < 0x80) return 1;
	if ((c & 0xE0) == 0xC0) return 2;
	if ((c & 0xF0) == 0xE0) return 3;
	if ((c & 0xF8) == 0xF0) return 4;
	return 1;
}

int bridge_offset_to_visual(const char* line, int byte_offset, int tab_width) {
	int visual = 0, i = 0, length;
	if (!line) return 0;
	length = (int)strlen(line);
	if (byte_offset < 0) byte_offset = 0;
	if (byte_offset > length) byte_offset = length;
	if (tab_width < 1) tab_width = 1;
	while (i < byte_offset) {
		unsigned char c = (unsigned char)line[i];
		if (c == '\t') {
			visual = bridge_next_tab_stop(visual, tab_width);
			i++;
		} else if (c == '\r') {
			/* a stray CR is not expected inside a line (Raven normalizes), skip it visually */
			i++;
		} else {
			int step = utf8_seq_len(c);
			if (i + step > byte_offset) {
				/* offset inside a UTF-8 sequence: count the character once and stop */
				visual += 1;
				break;
			}
			visual += 1;
			i += step;
		}
	}
	return visual;
}

int bridge_visual_to_offset(const char* line, int visual_col, int tab_width) {
	int visual = 0, i = 0, length;
	if (!line) return 0;
	length = (int)strlen(line);
	if (visual_col <= 0) return 0;
	if (tab_width < 1) tab_width = 1;
	while (i < length) {
		unsigned char c = (unsigned char)line[i];
		if (c == '\r') {
			/* zero-width, as in bridge_offset_to_visual */
			i++;
			continue;
		}
		if (c == '\t') {
			int next = bridge_next_tab_stop(visual, tab_width);
			if (next > visual_col) break;
			visual = next;
			i++;
		} else {
			int step = utf8_seq_len(c);
			if (i + step > length) step = 1;
			if (visual + 1 > visual_col) break;
			visual += 1;
			i += step;
		}
	}
	return i;
}

int bridge_visual_width(const char* line, int tab_width) {
	if (!line) return 0;
	return bridge_offset_to_visual(line, (int)strlen(line), tab_width);
}

/* ---------------------------------------------------------------------------
 *  Lifecycle
 * ------------------------------------------------------------------------- */

void bridge_init(EditorBridge* b, Rid editor) {
	if (!b) return;
	b->editor = editor;
}

void bridge_detach(EditorBridge* b) {
	if (!b) return;
	b->editor = R_INVALID_ID;
}

int bridge_is_valid(const EditorBridge* b) {
	return b && b->editor != R_INVALID_ID && Rwidget_is_valid(b->editor) &&
		Rwidget_get_type(b->editor) == R_WIDGET_TEXT_EDITOR;
}

/* ---------------------------------------------------------------------------
 *  Content
 * ------------------------------------------------------------------------- */

void bridge_set_text(EditorBridge* b, const char* text) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_set_text(b->editor, text ? text : "");
}

char* bridge_get_text_copy(const EditorBridge* b, size_t* out_length) {
	const char* text;
	size_t length;
	char* copy;
	if (!bridge_is_valid(b)) {
		if (out_length) *out_length = 0;
		return NULL;
	}
	text = Rtext_editor_get_text(b->editor);
	length = text ? strlen(text) : 0;
	copy = (char*)malloc(length + 1);
	if (!copy) return NULL;
	if (length) memcpy(copy, text, length);
	copy[length] = '\0';
	if (out_length) *out_length = length;
	return copy;
}

int bridge_get_length(const EditorBridge* b) {
	if (!bridge_is_valid(b)) return 0;
	return Rtext_editor_get_length(b->editor);
}

int bridge_line_count(const EditorBridge* b) {
	if (!bridge_is_valid(b)) return 0;
	return Rtext_editor_get_line_count(b->editor);
}

const char* bridge_line(const EditorBridge* b, int line) {
	if (!bridge_is_valid(b)) return NULL;
	return Rtext_editor_get_line(b->editor, line);
}

int bridge_line_length(const EditorBridge* b, int line) {
	const char* text = bridge_line(b, line);
	return text ? (int)strlen(text) : 0;
}

/* ---------------------------------------------------------------------------
 *  Cursor and selection
 * ------------------------------------------------------------------------- */

void bridge_set_cursor(EditorBridge* b, EdPos pos) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_set_cursor(b->editor, pos.line, pos.col);
}

EdPos bridge_get_cursor(const EditorBridge* b) {
	EdPos pos = { 0, 0 };
	if (!bridge_is_valid(b)) return pos;
	Rtext_editor_get_cursor(b->editor, &pos.line, &pos.col);
	return pos;
}

void bridge_set_selection(EditorBridge* b, EdPos from, EdPos to) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_select(b->editor, from.line, from.col, to.line, to.col);
}

int bridge_get_selection(const EditorBridge* b, EdPos* from, EdPos* to) {
	if (!bridge_is_valid(b)) return 0;
	{
		int fl = 0, fc = 0, tl = 0, tc = 0;
		if (!Rtext_editor_get_selection(b->editor, &fl, &fc, &tl, &tc)) return 0;
		if (from) { from->line = fl; from->col = fc; }
		if (to) { to->line = tl; to->col = tc; }
		return 1;
	}
}

void bridge_select_all(EditorBridge* b) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_select_all(b->editor);
}

char* bridge_get_selected_text_copy(const EditorBridge* b) {
	const char* text;
	size_t length;
	char* copy;
	if (!bridge_is_valid(b)) return NULL;
	text = Rtext_editor_get_selected_text(b->editor);
	length = text ? strlen(text) : 0;
	copy = (char*)malloc(length + 1);
	if (!copy) return NULL;
	if (length) memcpy(copy, text, length);
	copy[length] = '\0';
	return copy;
}

/* ---------------------------------------------------------------------------
 *  Multi cursor
 * ------------------------------------------------------------------------- */

void bridge_clear_extra_cursors(EditorBridge* b) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_clear_cursors(b->editor);
}

int bridge_cursor_count(const EditorBridge* b) {
	if (!bridge_is_valid(b)) return 0;
	return Rtext_editor_get_cursor_count(b->editor);
}

int bridge_get_cursor_at(const EditorBridge* b, int index, EdPos* caret, EdPos* anchor) {
	int cl = 0, cc = 0, al = 0, ac = 0;
	if (!bridge_is_valid(b)) return 0;
	if (!Rtext_editor_get_cursor_at(b->editor, index, &cl, &cc, &al, &ac)) return 0;
	if (caret) { caret->line = cl; caret->col = cc; }
	if (anchor) { anchor->line = al; anchor->col = ac; }
	return 1;
}

int bridge_main_cursor_index(const EditorBridge* b) {
	if (!bridge_is_valid(b)) return 0;
	return Rtext_editor_get_main_cursor(b->editor);
}

int bridge_set_line_selections(EditorBridge* b, const BridgeLineSel* sels, int count, int main_index) {
	int i;
	if (!bridge_is_valid(b) || !sels || count <= 0) return 0;
	if (main_index < 0 || main_index >= count) main_index = 0;
	/* Rtext_editor_select resets to a single main cursor. */
	Rtext_editor_select(b->editor, sels[main_index].anchor.line, sels[main_index].anchor.col,
		sels[main_index].caret.line, sels[main_index].caret.col);
	for (i = 0; i < count; i++) {
		if (i == main_index) continue;
		Rtext_editor_add_selection(b->editor, sels[i].anchor.line, sels[i].anchor.col, sels[i].caret.line, sels[i].caret.col);
	}
	return 1;
}

/* ---------------------------------------------------------------------------
 *  Edits
 * ------------------------------------------------------------------------- */

void bridge_replace_range(EditorBridge* b, EdPos from, EdPos to, const char* text) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_select(b->editor, from.line, from.col, to.line, to.col);
	Rtext_editor_insert_text(b->editor, text ? text : "");
}

/*
 * Offset of `pos` inside the block that starts at `start` (same line
 * numbering), given the line lengths fetched before any edit. Returns -1 when
 * the position is before `start` or outside the block.
 */
static long block_offset(const EditorBridge* b, EdPos start, int end_line, EdPos pos) {
	long offset = 0;
	int line;
	if (pos.line < start.line || pos.line > end_line) return -1;
	for (line = start.line; line < pos.line; line++) {
		int len = bridge_line_length(b, line);
		int begin = line == start.line ? start.col : 0;
		offset += (long)(len - begin) + 1;
	}
	offset += (long)(pos.col - (pos.line == start.line ? start.col : 0));
	return offset;
}

int bridge_batch_replace(EditorBridge* b, const BridgeEdit* edits, int count) {
	EdPos span_from, span_to;
	char* block;
	char* result;
	size_t block_len = 0, result_len = 0, result_cap;
	long cursor = 0;
	int line, i, applied = 0;

	if (!bridge_is_valid(b) || !edits || count <= 0) return 0;
	span_from = edits[0].from;
	span_to = edits[count - 1].to;

	/* Build the current block text from span_from to span_to (inclusive lines, '\n' between). */
	{
		size_t cap = 64;
		block = (char*)malloc(cap);
		if (!block) return 0;
		block[0] = '\0';
		for (line = span_from.line; line <= span_to.line; line++) {
			const char* text = bridge_line(b, line);
			size_t len = text ? strlen(text) : 0;
			size_t begin = line == span_from.line ? (size_t)span_from.col : 0;
			size_t end = line == span_to.line ? (size_t)span_to.col : len;
			size_t piece;
			if (begin > len) begin = len;
			if (end > len) end = len;
			if (end < begin) end = begin;
			piece = end - begin;
			if (block_len + piece + 2 > cap) {
				char* grown;
				while (block_len + piece + 2 > cap) cap *= 2;
				grown = (char*)realloc(block, cap);
				if (!grown) { free(block); return 0; }
				block = grown;
			}
			if (piece) memcpy(block + block_len, text + begin, piece);
			block_len += piece;
			if (line < span_to.line) block[block_len++] = '\n';
		}
		block[block_len] = '\0';
	}

	/* Assemble the new block: unchanged pieces plus each edit's text. */
	result_cap = block_len + 64;
	result = (char*)malloc(result_cap);
	if (!result) { free(block); return 0; }
	result[0] = '\0';
	for (i = 0; i < count; i++) {
		long from = block_offset(b, span_from, span_to.line, edits[i].from);
		long to = block_offset(b, span_from, span_to.line, edits[i].to);
		size_t text_len = edits[i].text ? strlen(edits[i].text) : 0;
		size_t keep;
		if (from < cursor || to < from || to > (long)block_len) continue; /* unsorted/overlapping: skip */
		keep = (size_t)(from - cursor);
		if (result_len + keep + text_len + 1 > result_cap) {
			char* grown;
			while (result_len + keep + text_len + 1 > result_cap) result_cap *= 2;
			grown = (char*)realloc(result, result_cap);
			if (!grown) { free(result); free(block); return 0; }
			result = grown;
		}
		if (keep) memcpy(result + result_len, block + cursor, keep);
		result_len += keep;
		if (text_len) memcpy(result + result_len, edits[i].text, text_len);
		result_len += text_len;
		cursor = to;
		applied++;
	}
	if (applied == 0) { free(result); free(block); return 0; }
	{
		size_t keep = block_len - (size_t)cursor;
		if (result_len + keep + 1 > result_cap) {
			char* grown = (char*)realloc(result, result_len + keep + 1);
			if (!grown) { free(result); free(block); return 0; }
			result = grown;
		}
		if (keep) memcpy(result + result_len, block + cursor, keep);
		result_len += keep;
		result[result_len] = '\0';
	}
	free(block);

	/* One select + insert_text: one step in Raven's undo history. */
	Rtext_editor_select(b->editor, span_from.line, span_from.col, span_to.line, span_to.col);
	Rtext_editor_insert_text(b->editor, result);
	free(result);
	return applied;
}

void bridge_insert(EditorBridge* b, const char* text) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_insert_text(b->editor, text ? text : "");
}

void bridge_delete_selection(EditorBridge* b) {
	if (!bridge_is_valid(b)) return;
	/* insert_text("") replaces the selection by nothing; with no selection it records nothing harmful */
	Rtext_editor_insert_text(b->editor, "");
}

void bridge_undo(EditorBridge* b) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_undo(b->editor);
}

void bridge_redo(EditorBridge* b) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_redo(b->editor);
}

int bridge_can_undo(const EditorBridge* b) {
	if (!bridge_is_valid(b)) return 0;
	return Rtext_editor_can_undo(b->editor);
}

int bridge_can_redo(const EditorBridge* b) {
	if (!bridge_is_valid(b)) return 0;
	return Rtext_editor_can_redo(b->editor);
}

void bridge_scroll_to_line(EditorBridge* b, int line) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_scroll_to_line(b->editor, line);
}

/* ---------------------------------------------------------------------------
 *  Search
 * ------------------------------------------------------------------------- */

void bridge_set_search(EditorBridge* b, const char* query, Ruint flags) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_set_search(b->editor, query, flags);
}

int bridge_find_next(EditorBridge* b) {
	if (!bridge_is_valid(b)) return 0;
	return Rtext_editor_find_next(b->editor);
}

int bridge_find_previous(EditorBridge* b) {
	if (!bridge_is_valid(b)) return 0;
	return Rtext_editor_find_previous(b->editor);
}

int bridge_get_match_count(const EditorBridge* b) {
	if (!bridge_is_valid(b)) return 0;
	return Rtext_editor_get_match_count(b->editor);
}

int bridge_replace(EditorBridge* b, const char* replacement) {
	if (!bridge_is_valid(b)) return 0;
	return Rtext_editor_replace(b->editor, replacement);
}

int bridge_replace_all(EditorBridge* b, const char* replacement) {
	if (!bridge_is_valid(b)) return 0;
	return Rtext_editor_replace_all(b->editor, replacement);
}

void bridge_show_find(EditorBridge* b, int replace) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_show_find(b->editor, replace ? R_TRUE : R_FALSE);
}

void bridge_hide_find(EditorBridge* b) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_hide_find(b->editor);
}

int bridge_is_find_shown(const EditorBridge* b) {
	if (!bridge_is_valid(b)) return 0;
	return Rtext_editor_is_find_shown(b->editor);
}

/* ---------------------------------------------------------------------------
 *  Options and callbacks
 * ------------------------------------------------------------------------- */

void bridge_set_read_only(EditorBridge* b, int on) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_set_read_only(b->editor, on ? R_TRUE : R_FALSE);
}

void bridge_set_word_wrap(EditorBridge* b, int on) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_set_word_wrap(b->editor, on ? R_TRUE : R_FALSE);
}

void bridge_set_line_numbers(EditorBridge* b, int on) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_set_line_numbers(b->editor, on ? R_TRUE : R_FALSE);
}

void bridge_set_tab_size(EditorBridge* b, int spaces) {
	if (!bridge_is_valid(b)) return;
	if (spaces < 1) spaces = 1;
	if (spaces > 16) spaces = 16;
	Rtext_editor_set_tab_size(b->editor, spaces);
}

void bridge_set_tab_inserts_spaces(EditorBridge* b, int on) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_set_tab_inserts_spaces(b->editor, on ? R_TRUE : R_FALSE);
}

void bridge_set_language(EditorBridge* b, const char* language) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_set_language(b->editor, language);
}

void bridge_set_completion(EditorBridge* b, int on) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_set_completion(b->editor, on ? R_TRUE : R_FALSE);
}

void bridge_set_placeholder(EditorBridge* b, const char* text) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_set_placeholder(b->editor, text);
}

void bridge_set_font(EditorBridge* b, Rid font, float size) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_set_font(b->editor, font, size);
}

void bridge_set_changed_callback(EditorBridge* b, RTextEditorChangedCallback cb, void* user_data) {
	if (!bridge_is_valid(b)) return;
	Rtext_editor_set_changed_callback(b->editor, cb, user_data);
}

void bridge_set_event_callback(EditorBridge* b, RWidgetEventCallback cb, void* user_data) {
	if (!bridge_is_valid(b)) return;
	Rwidget_set_event_callback(b->editor, cb, user_data);
}
