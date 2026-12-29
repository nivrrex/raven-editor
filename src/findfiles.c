/*
 * findfiles.c - find-in-files scanning with optional StringZilla.
 */
#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L

#include "findfiles.h"
#include "fileload.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef RAVEN_EDITOR_HAVE_STRINGZILLA
#if RAVEN_EDITOR_HAVE_STRINGZILLA
#include <stringzilla/stringzilla.h>
#define FINDFILES_HAVE_SZ 1
#endif
#endif
#ifndef FINDFILES_HAVE_SZ
#define FINDFILES_HAVE_SZ 0
#endif

int findfiles_stringzilla_available(void) {
	return FINDFILES_HAVE_SZ;
}

const char* findfiles_backend_name(int use_sz) {
	if (use_sz && FINDFILES_HAVE_SZ) return "StringZilla";
	return "memmem";
}

long long findfiles_scan_buffer(const char* data, size_t size, const char* query, size_t query_len, int use_sz) {
	long long matches = 0;
	const char* cursor;
	size_t remaining;
	if (!data || !query || query_len == 0 || size < query_len) return 0;
	cursor = data;
	remaining = size;
#if FINDFILES_HAVE_SZ
	if (use_sz) {
		while (remaining >= query_len) {
			sz_cptr_t found = sz_find(cursor, (sz_size_t)remaining, query, (sz_size_t)query_len);
			size_t offset;
			if (!found) break;
			offset = (size_t)(found - cursor);
			matches++;
			cursor = found + query_len;
			remaining -= offset + query_len;
		}
		return matches;
	}
#endif
	(void)use_sz;
	while (remaining >= query_len) {
		const char* found = NULL;
		size_t offset;
#ifdef _WIN32
		{
			size_t i;
			for (i = 0; i + query_len <= remaining; i++) {
				const char* p = (const char*)memchr(cursor + i, query[0], remaining - i - query_len + 1);
				if (!p) break;
				i = (size_t)(p - cursor);
				if (memcmp(p, query, query_len) == 0) {
					found = p;
					break;
				}
			}
		}
#else
		found = (const char*)memmem(cursor, remaining, query, query_len);
#endif
		if (!found) break;
		offset = (size_t)(found - cursor);
		matches++;
		cursor = found + query_len;
		remaining -= offset + query_len;
	}
	return matches;
}

int findfiles_scan_file(const char* path, const char* query, int use_sz, long long* out_matches) {
	FileLoadOptions opts;
	LoadedFile file;
	size_t query_len;
	long long matches;
	if (out_matches) *out_matches = 0;
	if (!path || !query || !query[0]) return 0;
	query_len = strlen(query);
	memset(&opts, 0, sizeof(opts));
	opts.mmap_threshold = FILELOAD_DEFAULT_MMAP_THRESHOLD;
	if (!fileload_load(path, &opts, &file)) return 0;
	matches = findfiles_scan_buffer(file.raw, file.size, query, query_len, use_sz);
	fileload_unload(&file);
	if (out_matches) *out_matches = matches;
	return 1;
}

int findfiles_scan_dir(const char* dir, const char* query, int use_sz, size_t max_file_size, FindFilesResult* out) {
	DIR* handle;
	struct dirent* entry;
	if (out) memset(out, 0, sizeof(*out));
	if (!dir || !query || !query[0]) return 0;
	handle = opendir(dir);
	if (!handle) return 0;
	while ((entry = readdir(handle)) != NULL) {
		char path[1024];
		struct stat st;
		long long matches = 0;
		if (entry->d_name[0] == '.') continue;
		if (snprintf(path, sizeof(path), "%s/%s", dir, entry->d_name) >= (int)sizeof(path)) continue;
		if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
		if (max_file_size > 0 && (size_t)st.st_size > max_file_size) continue;
		if (!findfiles_scan_file(path, query, use_sz, &matches)) continue;
		if (out) {
			out->files_scanned++;
			if (matches > 0) {
				out->files_with_matches++;
				out->matches += matches;
			}
		}
	}
	closedir(handle);
	return 1;
}
