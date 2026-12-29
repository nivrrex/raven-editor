/*
 * findfiles.h - "find in files" pre-scan used by the Find in Files action.
 * Optional StringZilla acceleration (ENABLE_STRINGZILLA) is used only here;
 * Raven's own editor find (Rtext_editor_set_search/find_next) is never replaced.
 */
#ifndef RAVEN_EDITOR_FINDFILES_H
#define RAVEN_EDITOR_FINDFILES_H

#include <stddef.h>

typedef struct FindFilesResult {
	int files_scanned;
	int files_with_matches;
	long long matches;
} FindFilesResult;

/* 1 when the build includes StringZilla, 0 otherwise. */
int findfiles_stringzilla_available(void);
/* Name of the backend for a given use_sz request ("StringZilla" or "memmem"). */
const char* findfiles_backend_name(int use_sz);
/* Counts non-overlapping matches of query in a buffer. Returns match count. */
long long findfiles_scan_buffer(const char* data, size_t size, const char* query, size_t query_len, int use_sz);
/* Loads a file (mmap above threshold, heap below) and counts matches. Returns 1 on success. */
int findfiles_scan_file(const char* path, const char* query, int use_sz, long long* out_matches);
/* Scans regular files directly inside `dir` (not recursive), skipping dot files and files
 * larger than max_file_size. Returns 1 on success. */
int findfiles_scan_dir(const char* dir, const char* query, int use_sz, size_t max_file_size, FindFilesResult* out);

#endif /* RAVEN_EDITOR_FINDFILES_H */
