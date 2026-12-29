/*
 * lineedit.c - pure line editing transforms.
 */
#include "lineedit.h"

#include <stdlib.h>
#include <string.h>

static char* dup_string(const char* text) {
	size_t length = text ? strlen(text) : 0;
	char* copy = (char*)malloc(length + 1);
	if (!copy) return NULL;
	if (length) memcpy(copy, text, length);
	copy[length] = '\0';
	return copy;
}

void lineedit_block_init(LineEditBlock* block) {
	if (!block) return;
	block->lines = NULL;
	block->count = 0;
	block->capacity = 0;
}

void lineedit_block_free(LineEditBlock* block) {
	int i;
	if (!block) return;
	for (i = 0; i < block->count; i++) free(block->lines[i]);
	free(block->lines);
	block->lines = NULL;
	block->count = 0;
	block->capacity = 0;
}

int lineedit_block_push(LineEditBlock* block, const char* line) {
	char* copy;
	if (!block) return 0;
	if (block->count == block->capacity) {
		int capacity = block->capacity ? block->capacity * 2 : 8;
		char** grown = (char**)realloc(block->lines, sizeof(char*) * (size_t)capacity);
		if (!grown) return 0;
		block->lines = grown;
		block->capacity = capacity;
	}
	copy = dup_string(line);
	if (!copy) return 0;
	block->lines[block->count++] = copy;
	return 1;
}

static int block_insert(LineEditBlock* block, int index, const char* line) {
	int i;
	char* copy;
	if (!block || index < 0 || index > block->count) return 0;
	if (block->count == block->capacity) {
		int capacity = block->capacity ? block->capacity * 2 : 8;
		char** grown = (char**)realloc(block->lines, sizeof(char*) * (size_t)capacity);
		if (!grown) return 0;
		block->lines = grown;
		block->capacity = capacity;
	}
	copy = dup_string(line);
	if (!copy) return 0;
	for (i = block->count; i > index; i--) block->lines[i] = block->lines[i - 1];
	block->lines[index] = copy;
	block->count++;
	return 1;
}

static void block_remove(LineEditBlock* block, int index) {
	int i;
	if (!block || index < 0 || index >= block->count) return;
	free(block->lines[index]);
	for (i = index; i + 1 < block->count; i++) block->lines[i] = block->lines[i + 1];
	block->count--;
}

char* lineedit_block_join(const LineEditBlock* block, size_t* out_length) {
	size_t total = 0, at = 0;
	char* result;
	int i;
	if (!block) {
		if (out_length) *out_length = 0;
		return NULL;
	}
	for (i = 0; i < block->count; i++) total += strlen(block->lines[i]) + (i + 1 < block->count ? 1 : 0);
	result = (char*)malloc(total + 1);
	if (!result) return NULL;
	for (i = 0; i < block->count; i++) {
		size_t len = strlen(block->lines[i]);
		if (len) memcpy(result + at, block->lines[i], len);
		at += len;
		if (i + 1 < block->count) result[at++] = '\n';
	}
	result[at] = '\0';
	if (out_length) *out_length = at;
	return result;
}

int lineedit_delete_lines(LineEditBlock* block, int first, int last) {
	int removed;
	if (!block || block->count <= 0) return 0;
	if (first < 0) first = 0;
	if (last >= block->count) last = block->count - 1;
	if (first > last) return 0;
	removed = last - first + 1;
	while (last >= first) {
		block_remove(block, first);
		last--;
	}
	return removed;
}

int lineedit_duplicate_lines(LineEditBlock* block, int first, int last, int* out_first, int* out_last) {
	int count, i, at;
	if (!block || block->count <= 0) return 0;
	if (first < 0) first = 0;
	if (last >= block->count) last = block->count - 1;
	if (first > last) return 0;
	count = last - first + 1;
	at = last + 1;
	for (i = 0; i < count; i++) {
		if (!block_insert(block, at, block->lines[first + i])) break;
		at++;
	}
	if (out_first) *out_first = last + 1;
	if (out_last) *out_last = last + count;
	return count;
}

int lineedit_move_lines(LineEditBlock* block, int first, int last, int delta, int* out_first, int* out_last) {
	int count, i;
	char** moved;
	if (!block || block->count <= 0) return 0;
	if (first < 0) first = 0;
	if (last >= block->count) last = block->count - 1;
	if (first > last) return 0;
	if (delta != -1 && delta != 1) return 0;
	if (delta < 0 && first == 0) return 0;
	if (delta > 0 && last >= block->count - 1) return 0;
	count = last - first + 1;
	moved = (char**)malloc(sizeof(char*) * (size_t)count);
	if (!moved) return 0;
	for (i = 0; i < count; i++) moved[i] = block->lines[first + i];
	if (delta < 0) {
		/* prev line goes after the block */
		block->lines[last] = block->lines[first - 1];
		for (i = 0; i < count; i++) block->lines[first - 1 + i] = moved[i];
	} else {
		/* next line goes before the block */
		block->lines[first] = block->lines[last + 1];
		for (i = 0; i < count; i++) block->lines[first + 1 + i] = moved[i];
	}
	free(moved);
	if (out_first) *out_first = first + delta;
	if (out_last) *out_last = last + delta;
	return 1;
}

static int is_blank(const char* line) {
	while (*line == ' ' || *line == '\t') line++;
	return *line == '\0';
}

static int leading_ws(const char* line) {
	int i = 0;
	while (line[i] == ' ' || line[i] == '\t') i++;
	return i;
}

int lineedit_toggle_comment(LineEditBlock* block, const char* token) {
	int i, any = 0, all_commented = 1, changed = 0;
	size_t token_len;
	if (!block || !token || !token[0]) return 0;
	token_len = strlen(token);
	for (i = 0; i < block->count; i++) {
		const char* line = block->lines[i];
		int ws;
		if (is_blank(line)) continue;
		any = 1;
		ws = leading_ws(line);
		if (strncmp(line + ws, token, token_len) != 0) all_commented = 0;
	}
	if (!any) return 0;
	for (i = 0; i < block->count; i++) {
		const char* line = block->lines[i];
		int ws;
		char* next;
		size_t len;
		if (is_blank(line)) continue;
		ws = leading_ws(line);
		len = strlen(line);
		if (all_commented) {
			size_t remove_len = token_len;
			if (line[ws + token_len] == ' ') remove_len++;
			next = (char*)malloc(len - remove_len + 1);
			if (!next) continue;
			memcpy(next, line, (size_t)ws);
			memcpy(next + ws, line + ws + remove_len, len - (size_t)ws - remove_len);
			next[len - remove_len] = '\0';
			free(block->lines[i]);
			block->lines[i] = next;
			changed++;
		} else if (strncmp(line + ws, token, token_len) != 0) {
			/* insert token + space after the leading whitespace */
			next = (char*)malloc(len + token_len + 2);
			if (!next) continue;
			memcpy(next, line, (size_t)ws);
			memcpy(next + ws, token, token_len);
			next[ws + token_len] = ' ';
			memcpy(next + ws + token_len + 1, line + ws, len - (size_t)ws);
			next[len + token_len + 1] = '\0';
			free(block->lines[i]);
			block->lines[i] = next;
			changed++;
		}
	}
	return changed;
}

int lineedit_toggle_block_comment(LineEditBlock* block, const char* start, const char* end) {
	int i, any = 0, all_wrapped = 1, changed = 0;
	size_t start_len, end_len;
	if (!block || !start || !start[0] || !end || !end[0]) return 0;
	start_len = strlen(start);
	end_len = strlen(end);
	for (i = 0; i < block->count; i++) {
		const char* line = block->lines[i];
		int ws;
		size_t len;
		if (is_blank(line)) continue;
		any = 1;
		ws = leading_ws(line);
		len = strlen(line);
		if (strncmp(line + ws, start, start_len) != 0 ||
			len < (size_t)ws + start_len + end_len ||
			strncmp(line + len - end_len, end, end_len) != 0) all_wrapped = 0;
	}
	if (!any) return 0;
	for (i = 0; i < block->count; i++) {
		const char* line = block->lines[i];
		int ws;
		size_t len;
		char* next;
		if (is_blank(line)) continue;
		ws = leading_ws(line);
		len = strlen(line);
		if (all_wrapped) {
			/* remove "start " prefix and " end" suffix */
			size_t prefix = start_len;
			size_t suffix = end_len;
			size_t inner;
			if (line[ws + start_len] == ' ') prefix++;
			if (len > (size_t)ws + prefix + suffix && line[len - suffix - 1] == ' ') suffix++;
			inner = len - (size_t)ws - prefix - suffix;
			next = (char*)malloc((size_t)ws + inner + 1);
			if (!next) continue;
			memcpy(next, line, (size_t)ws);
			memcpy(next + ws, line + ws + prefix, inner);
			next[ws + inner] = '\0';
		} else {
			next = (char*)malloc(len + start_len + end_len + 3);
			if (!next) continue;
			memcpy(next, line, (size_t)ws);
			memcpy(next + ws, start, start_len);
			next[ws + start_len] = ' ';
			memcpy(next + ws + start_len + 1, line + ws, len - (size_t)ws);
			memcpy(next + len + start_len + 1, " ", 1);
			memcpy(next + len + start_len + 2, end, end_len);
			next[len + start_len + 2 + end_len] = '\0';
		}
		free(block->lines[i]);
		block->lines[i] = next;
		changed++;
	}
	return changed;
}
