/*
 * lineedit.h - pure line-editing transforms (no Raven dependency, unit-testable).
 *
 * A block is a list of lines without their '\n' separators, as Raven exposes
 * them. The application extracts the affected lines, calls one of these
 * functions, and writes the resulting block back through EditorBridge as a
 * single undo step.
 */
#ifndef RAVEN_EDITOR_LINEEDIT_H
#define RAVEN_EDITOR_LINEEDIT_H

#include <stddef.h>

typedef struct LineEditBlock {
	char** lines;
	int count;
	int capacity;
} LineEditBlock;

void lineedit_block_init(LineEditBlock* block);
void lineedit_block_free(LineEditBlock* block);
int lineedit_block_push(LineEditBlock* block, const char* line);
/* Joins lines with '\n' (no trailing newline). Caller frees with free(). */
char* lineedit_block_join(const LineEditBlock* block, size_t* out_length);

/* Removes lines [first, last] (inclusive, clamped). Returns number removed. */
int lineedit_delete_lines(LineEditBlock* block, int first, int last);
/* Duplicates lines [first, last] right after `last`. Outputs the duplicated range. */
int lineedit_duplicate_lines(LineEditBlock* block, int first, int last, int* out_first, int* out_last);
/* Moves lines [first, last] by delta (-1 up, +1 down). Returns 1 when moved. */
int lineedit_move_lines(LineEditBlock* block, int first, int last, int delta, int* out_first, int* out_last);

/*
 * Toggles a line comment token on every non-blank line of the block.
 * If every non-blank line already starts with the token (after leading
 * whitespace), the token and one following space are removed; otherwise the
 * token and a space are inserted after the leading whitespace of the lines
 * that are not commented yet. Returns the number of lines changed.
 */
int lineedit_toggle_comment(LineEditBlock* block, const char* token);

/*
 * Toggles a block comment wrapper (start ... end) on every non-blank line:
 * unwraps when every non-blank line is already wrapped, wraps otherwise.
 * Returns the number of lines changed.
 */
int lineedit_toggle_block_comment(LineEditBlock* block, const char* start, const char* end);

#endif /* RAVEN_EDITOR_LINEEDIT_H */
