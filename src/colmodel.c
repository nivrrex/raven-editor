/*
 * colmodel.c - pure column selection model and rectangle operations.
 */
#include "colmodel.h"
#include "editor_bridge.h"

#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------------------
 *  Selection model
 * ------------------------------------------------------------------------- */

void colsel_init(ColumnSelection* sel) {
	if (!sel) return;
	memset(sel, 0, sizeof(*sel));
}

void colsel_clear(ColumnSelection* sel) {
	if (!sel) return;
	sel->active = 0;
	sel->anchor.line = 0;
	sel->anchor.visual_col = 0;
	sel->caret.line = 0;
	sel->caret.visual_col = 0;
}

int colsel_is_active(const ColumnSelection* sel) {
	return sel && sel->active;
}

void colsel_begin(ColumnSelection* sel, int line, int visual_col) {
	if (!sel) return;
	if (line < 0) line = 0;
	if (visual_col < 0) visual_col = 0;
	sel->active = 1;
	sel->anchor.line = line;
	sel->anchor.visual_col = visual_col;
	sel->caret = sel->anchor;
}

void colsel_set_caret(ColumnSelection* sel, int line, int visual_col) {
	if (!sel) return;
	if (line < 0) line = 0;
	if (visual_col < 0) visual_col = 0;
	sel->caret.line = line;
	sel->caret.visual_col = visual_col;
}

void colsel_extend(ColumnSelection* sel, int delta_line, int delta_col, int line_count) {
	int line, col;
	if (!sel || !sel->active) return;
	if (line_count < 1) line_count = 1;
	line = sel->caret.line + delta_line;
	col = sel->caret.visual_col + delta_col;
	if (line < 0) line = 0;
	if (line >= line_count) line = line_count - 1;
	if (col < 0) col = 0;
	if (col > 1000000) col = 1000000;
	sel->caret.line = line;
	sel->caret.visual_col = col;
}

void colsel_bounds(const ColumnSelection* sel, int* first_line, int* last_line, int* left_col, int* right_col) {
	int fl, ll, lc, rc;
	if (!sel) {
		if (first_line) *first_line = 0;
		if (last_line) *last_line = 0;
		if (left_col) *left_col = 0;
		if (right_col) *right_col = 0;
		return;
	}
	fl = sel->anchor.line < sel->caret.line ? sel->anchor.line : sel->caret.line;
	ll = sel->anchor.line > sel->caret.line ? sel->anchor.line : sel->caret.line;
	lc = sel->anchor.visual_col < sel->caret.visual_col ? sel->anchor.visual_col : sel->caret.visual_col;
	rc = sel->anchor.visual_col > sel->caret.visual_col ? sel->anchor.visual_col : sel->caret.visual_col;
	if (first_line) *first_line = fl;
	if (last_line) *last_line = ll;
	if (left_col) *left_col = lc;
	if (right_col) *right_col = rc;
}

/* ---------------------------------------------------------------------------
 *  Visual columns
 * ------------------------------------------------------------------------- */

int col_line_width(const char* line, int tab_width) {
	if (!line) return 0;
	return bridge_offset_to_visual(line, (int)strlen(line), tab_width);
}

int col_line_offset(const char* line, int visual_col, int tab_width) {
	if (!line) return 0;
	return bridge_visual_to_offset(line, visual_col, tab_width);
}

int col_text_width(const char* text, int tab_width) {
	if (!text) return 0;
	return bridge_offset_to_visual(text, (int)strlen(text), tab_width);
}

/* ---------------------------------------------------------------------------
 *  Result helpers
 * ------------------------------------------------------------------------- */

void coledit_result_free(ColEditResult* result) {
	if (!result) return;
	free(result->text);
	memset(result, 0, sizeof(*result));
}

static char* dup_range(const char* text, size_t from, size_t to) {
	char* out = (char*)malloc(to - from + 1);
	if (!out) return NULL;
	if (to > from) memcpy(out, text + from, to - from);
	out[to - from] = '\0';
	return out;
}

static char* make_spaces(int count) {
	char* out;
	int i;
	if (count < 0) count = 0;
	out = (char*)malloc((size_t)count + 1);
	if (!out) return NULL;
	for (i = 0; i < count; i++) out[i] = ' ';
	out[count] = '\0';
	return out;
}

static char* concat3(const char* a, const char* b, const char* c) {
	size_t la = a ? strlen(a) : 0, lb = b ? strlen(b) : 0, lc = c ? strlen(c) : 0;
	char* out = (char*)malloc(la + lb + lc + 1);
	if (!out) return NULL;
	if (la) memcpy(out, a, la);
	if (lb) memcpy(out + la, b, lb);
	if (lc) memcpy(out + la + lb, c, lc);
	out[la + lb + lc] = '\0';
	return out;
}

static char* build_lines(char** rows, int count, size_t* out_length) {
	size_t total = 0, at = 0;
	char* out;
	int i;
	for (i = 0; i < count; i++) total += strlen(rows[i]) + (i + 1 < count ? 1 : 0);
	out = (char*)malloc(total + 1);
	if (!out) return NULL;
	for (i = 0; i < count; i++) {
		size_t len = strlen(rows[i]);
		if (len) memcpy(out + at, rows[i], len);
		at += len;
		if (i + 1 < count) out[at++] = '\n';
	}
	out[at] = '\0';
	if (out_length) *out_length = at;
	return out;
}

/* ---------------------------------------------------------------------------
 *  Rectangle operations
 * ------------------------------------------------------------------------- */

int colmodel_replace(const char** lines, int line_count, int left, int right,
	const char* text, int tab_width, int pad_short, ColEditResult* out) {
	char** rows;
	int i, changed = 0;
	size_t length = 0;
	if (!out) return 0;
	memset(out, 0, sizeof(*out));
	if (!lines || line_count <= 0) return 0;
	if (!text) text = "";
	if (right < left) right = left;
	rows = (char**)calloc((size_t)line_count, sizeof(char*));
	if (!rows) return 0;
	for (i = 0; i < line_count; i++) {
		const char* line = lines[i] ? lines[i] : "";
		int width = col_line_width(line, tab_width);
		if (width < left) {
			if (pad_short) {
				char* spaces = make_spaces(left - width);
				rows[i] = concat3(line, spaces, text);
				free(spaces);
				changed = 1;
			} else {
				rows[i] = concat3(line, text, "");
				changed = 1;
			}
		} else {
			int from = col_line_offset(line, left, tab_width);
			int to = col_line_offset(line, right, tab_width);
			size_t len = strlen(line);
			char* prefix;
			char* suffix;
			if (to < from) to = from;
			prefix = dup_range(line, 0, (size_t)from);
			suffix = dup_range(line, (size_t)to, len);
			rows[i] = concat3(prefix, text, suffix);
			free(prefix);
			free(suffix);
			if (right > left) changed = 1;
			else changed = 1;
		}
		if (!rows[i]) {
			int j;
			for (j = 0; j < i; j++) free(rows[j]);
			free(rows);
			return 0;
		}
	}
	out->text = build_lines(rows, line_count, &length);
	for (i = 0; i < line_count; i++) free(rows[i]);
	free(rows);
	if (!out->text) return 0;
	out->length = length;
	out->line_count = line_count;
	out->changed = changed;
	return 1;
}

int colmodel_delete(const char** lines, int line_count, int left, int right,
	int tab_width, ColEditResult* out) {
	char** rows;
	int i, changed = 0;
	size_t length = 0;
	if (!out) return 0;
	memset(out, 0, sizeof(*out));
	if (!lines || line_count <= 0) return 0;
	if (right <= left) right = left + 1;
	rows = (char**)calloc((size_t)line_count, sizeof(char*));
	if (!rows) return 0;
	for (i = 0; i < line_count; i++) {
		const char* line = lines[i] ? lines[i] : "";
		int width = col_line_width(line, tab_width);
		size_t len = strlen(line);
		if (width <= left) {
			rows[i] = dup_range(line, 0, len);
		} else {
			int from = col_line_offset(line, left, tab_width);
			int to = col_line_offset(line, right, tab_width);
			char* prefix;
			char* suffix;
			if (to < from) to = from;
			if ((size_t)to > len) to = (int)len;
			prefix = dup_range(line, 0, (size_t)from);
			suffix = dup_range(line, (size_t)to, len);
			rows[i] = concat3(prefix, suffix, "");
			free(prefix);
			free(suffix);
			changed = 1;
		}
		if (!rows[i]) {
			int j;
			for (j = 0; j < i; j++) free(rows[j]);
			free(rows);
			return 0;
		}
	}
	out->text = build_lines(rows, line_count, &length);
	for (i = 0; i < line_count; i++) free(rows[i]);
	free(rows);
	if (!out->text) return 0;
	out->length = length;
	out->line_count = line_count;
	out->changed = changed;
	return 1;
}

char* colmodel_copy(const char** lines, int line_count, int left, int right,
	int tab_width, size_t* out_length, int* out_rows) {
	char** rows;
	char* text;
	int i;
	if (out_length) *out_length = 0;
	if (out_rows) *out_rows = 0;
	if (!lines || line_count <= 0) return NULL;
	if (right < left) right = left;
	rows = (char**)calloc((size_t)line_count, sizeof(char*));
	if (!rows) return NULL;
	for (i = 0; i < line_count; i++) {
		const char* line = lines[i] ? lines[i] : "";
		int width = col_line_width(line, tab_width);
		int from = col_line_offset(line, left < width ? left : width, tab_width);
		int to = col_line_offset(line, right < width ? right : width, tab_width);
		if (to < from) to = from;
		rows[i] = dup_range(line, (size_t)from, (size_t)to);
		if (!rows[i]) {
			int j;
			for (j = 0; j < i; j++) free(rows[j]);
			free(rows);
			return NULL;
		}
	}
	text = build_lines(rows, line_count, out_length);
	for (i = 0; i < line_count; i++) free(rows[i]);
	free(rows);
	if (out_rows) *out_rows = line_count;
	return text;
}

int colmodel_paste(const char** lines, int line_count, int col, const char* clip, size_t clip_length,
	int tab_width, int pad_short, ColEditResult* out) {
	char** rows;
	char** src;
	int src_count = 1, i, row_index = 0;
	int total;
	size_t length = 0, start = 0;
	if (!out) return 0;
	memset(out, 0, sizeof(*out));
	if (!clip) return 0;
	if (!lines) line_count = 0;
	for (i = 0; i < (int)clip_length; i++) if (clip[i] == '\n') src_count++;
	/* split the clipboard into rows (a trailing newline adds an empty row) */
	src = (char**)calloc((size_t)src_count, sizeof(char*));
	if (!src) return 0;
	for (i = 0; i <= (int)clip_length; i++) {
		if (i == (int)clip_length || clip[i] == '\n') {
			src[row_index] = dup_range(clip, start, (size_t)i);
			if (!src[row_index]) {
				int j;
				for (j = 0; j < row_index; j++) free(src[j]);
				free(src);
				return 0;
			}
			row_index++;
			start = (size_t)i + 1;
		}
	}
	total = src_count > line_count ? src_count : line_count;
	rows = (char**)calloc((size_t)total, sizeof(char*));
	if (!rows) {
		for (i = 0; i < src_count; i++) free(src[i]);
		free(src);
		return 0;
	}
	for (i = 0; i < total; i++) {
		const char* line = i < line_count && lines[i] ? lines[i] : "";
		if (i >= src_count) {
			rows[i] = dup_range(line, 0, strlen(line));
			continue;
		}
		{
			int width = col_line_width(line, tab_width);
			const char* row = src[i];
			if (width < col) {
				if (pad_short) {
					char* spaces = make_spaces(col - width);
					rows[i] = concat3(line, spaces, row);
					free(spaces);
				} else {
					rows[i] = concat3(line, row, "");
				}
			} else {
				int off = col_line_offset(line, col, tab_width);
				size_t len = strlen(line);
				char* prefix = dup_range(line, 0, (size_t)off);
				char* suffix = dup_range(line, (size_t)off, len);
				rows[i] = concat3(prefix, row, suffix);
				free(prefix);
				free(suffix);
			}
		}
		if (!rows[i]) {
			int j;
			for (j = 0; j < total; j++) free(rows[j]);
			free(rows);
			for (j = 0; j < src_count; j++) free(src[j]);
			free(src);
			return 0;
		}
	}
	out->text = build_lines(rows, total, &length);
	for (i = 0; i < total; i++) free(rows[i]);
	free(rows);
	for (i = 0; i < src_count; i++) free(src[i]);
	free(src);
	if (!out->text) return 0;
	out->length = length;
	out->line_count = total;
	out->changed = 1;
	return 1;
}

int colmodel_line_offsets(const char** lines, int line_count, int first_line, int last_line,
	int left, int right, int tab_width, int** out_from, int** out_to) {
	int count, i;
	int* froms;
	int* tos;
	if (out_from) *out_from = NULL;
	if (out_to) *out_to = NULL;
	if (!lines || line_count <= 0) return 0;
	if (first_line < 0) first_line = 0;
	if (last_line >= line_count) last_line = line_count - 1;
	if (first_line > last_line) return 0;
	count = last_line - first_line + 1;
	froms = (int*)malloc(sizeof(int) * (size_t)count);
	tos = (int*)malloc(sizeof(int) * (size_t)count);
	if (!froms || !tos) {
		free(froms);
		free(tos);
		return 0;
	}
	for (i = 0; i < count; i++) {
		const char* line = lines[first_line + i] ? lines[first_line + i] : "";
		int width = col_line_width(line, tab_width);
		int from_col = left < width ? left : width;
		int to_col = right < width ? right : width;
		if (to_col < from_col) to_col = from_col;
		froms[i] = col_line_offset(line, from_col, tab_width);
		tos[i] = col_line_offset(line, to_col, tab_width);
		if (tos[i] < froms[i]) tos[i] = froms[i];
	}
	if (out_from) *out_from = froms;
	else free(froms);
	if (out_to) *out_to = tos;
	else free(tos);
	return count;
}
