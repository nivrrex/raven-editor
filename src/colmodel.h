/*
 * colmodel.h - pure column-selection model and rectangle operations.
 *
 * A column selection is an anchor and a caret in (line, visual_column)
 * coordinates. Visual columns count a tab as advancing to the next tab stop
 * and a UTF-8 code point as one column (wide characters are a P2 refinement).
 * Lines shorter than the rectangle are never modified by selecting; inserting
 * or pasting pads them to the target column only when pad_short is set.
 */
#ifndef RAVEN_EDITOR_COLMODEL_H
#define RAVEN_EDITOR_COLMODEL_H

#include <stddef.h>

typedef struct ColPos {
	int line;
	int visual_col;
} ColPos;

typedef struct ColumnSelection {
	int active;
	ColPos anchor;
	ColPos caret;
} ColumnSelection;

void colsel_init(ColumnSelection* sel);
void colsel_clear(ColumnSelection* sel);
int colsel_is_active(const ColumnSelection* sel);
void colsel_begin(ColumnSelection* sel, int line, int visual_col);
void colsel_set_caret(ColumnSelection* sel, int line, int visual_col);
void colsel_extend(ColumnSelection* sel, int delta_line, int delta_col, int line_count);
/* Rectangle bounds: lines [first..last] inclusive, visual columns [left, right). */
void colsel_bounds(const ColumnSelection* sel, int* first_line, int* last_line, int* left_col, int* right_col);

/* Visual column <-> byte offset helpers (tab stops + UTF-8 code points). */
int col_line_width(const char* line, int tab_width);
int col_line_offset(const char* line, int visual_col, int tab_width);
int col_text_width(const char* text, int tab_width);

typedef struct ColEditResult {
	char* text; /* new block text, lines joined with '\n', no trailing newline; malloc'd */
	size_t length;
	int line_count;
	int changed;
} ColEditResult;

void coledit_result_free(ColEditResult* result);

/*
 * Replaces visual columns [left, right) on every line of the block by `text`.
 * When right <= left this is an insertion at `left`. Lines shorter than `left`
 * are padded with spaces up to `left` when pad_short is set, otherwise `text`
 * is appended at the end of the line.
 */
int colmodel_replace(const char** lines, int line_count, int left, int right,
	const char* text, int tab_width, int pad_short, ColEditResult* out);

/*
 * Deletes visual columns [left, right) on every line of the block. Lines
 * shorter than `left` are left unchanged; lines shorter than `right` lose
 * everything from `left` to their end.
 */
int colmodel_delete(const char** lines, int line_count, int left, int right,
	int tab_width, ColEditResult* out);

/*
 * Copies the rectangle [left, right): one row per line, clipped to the line
 * length, no padding. Rows are joined by '\n'. Caller frees the result.
 */
char* colmodel_copy(const char** lines, int line_count, int left, int right,
	int tab_width, size_t* out_length, int* out_rows);

/*
 * Pastes the rectangle text `clip` at visual column `col`, starting at line 0
 * of the block. Each clipboard row is inserted at `col` on the matching line;
 * rows beyond the block are appended as new lines (padded to `col` when
 * pad_short is set). Short lines are padded to `col` when pad_short is set,
 * otherwise the row is appended at the end of the line.
 */
int colmodel_paste(const char** lines, int line_count, int col, const char* clip, size_t clip_length,
	int tab_width, int pad_short, ColEditResult* out);

/*
 * Per-line byte offsets of the rectangle [left, right) on lines
 * [first_line..last_line] for the visual layer. Fills malloc'd arrays of
 * length (last_line - first_line + 1). Returns the number of entries.
 */
int colmodel_line_offsets(const char** lines, int line_count, int first_line, int last_line,
	int left, int right, int tab_width, int** out_from, int** out_to);

#endif /* RAVEN_EDITOR_COLMODEL_H */
