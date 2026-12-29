/*
 * fileload.c - mmap threshold loading, atomic saving, EOL detection.
 */
#define _POSIX_C_SOURCE 200809L

#include "fileload.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#include <io.h>
#endif

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

EolMode fileload_detect_eol(const char* data, size_t size) {
	size_t i, crlf = 0, lf = 0, cr = 0;
	if (!data || size == 0) return EOL_LF;
	/* no carriage return at all: LF (memchr is vectorized in libc) */
	if (!memchr(data, '\r', size)) return EOL_LF;
	for (i = 0; i < size; i++) {
		if (data[i] == '\r') {
			if (i + 1 < size && data[i + 1] == '\n') {
				crlf++;
				i++;
			} else {
				cr++;
			}
		} else if (data[i] == '\n') {
			lf++;
		}
	}
	if (crlf == 0 && cr == 0) return EOL_LF;
	if (lf == 0 && cr == 0) return EOL_CRLF;
	return EOL_MIXED;
}

/* Reads the whole file from fd into a malloc'd NUL-terminated buffer. */
static char* read_fd_all(int fd, size_t size, size_t* out_size) {
	char* buffer = (char*)malloc(size + 1);
	size_t done = 0;
	if (!buffer) return NULL;
	while (done < size) {
		ssize_t got = read(fd, buffer + done, size - done);
		if (got < 0) {
			if (errno == EINTR) continue;
			free(buffer);
			return NULL;
		}
		if (got == 0) break;
		done += (size_t)got;
	}
	buffer[done] = '\0';
	if (out_size) *out_size = done;
	return buffer;
}

int fileload_load(const char* path, const FileLoadOptions* options, LoadedFile* out) {
	FileLoadOptions opts;
	struct stat st;
	int fd;
	if (!out) return 0;
	memset(out, 0, sizeof(*out));
	if (!path || !path[0]) return 0;
	memset(&opts, 0, sizeof(opts));
	opts.mmap_threshold = options ? options->mmap_threshold : FILELOAD_DEFAULT_MMAP_THRESHOLD;
	if (options) {
		opts.force_heap = options->force_heap;
		opts.force_mmap_fail = options->force_mmap_fail;
	}
	fd = open(path, O_RDONLY);
	if (fd < 0) return 0;
	if (fstat(fd, &st) != 0) {
		close(fd);
		return 0;
	}
	if (!S_ISREG(st.st_mode)) {
		/* Not a regular file (FIFO, device...): no size to map, fall back to streaming read. */
		size_t capacity = 65536, length = 0;
		char* buffer = (char*)malloc(capacity);
		if (!buffer) { close(fd); return 0; }
		for (;;) {
			ssize_t got;
			if (length + 1 >= capacity) {
				char* grown;
				capacity *= 2;
				grown = (char*)realloc(buffer, capacity);
				if (!grown) { free(buffer); close(fd); return 0; }
				buffer = grown;
			}
			got = read(fd, buffer + length, capacity - length - 1);
			if (got < 0) {
				if (errno == EINTR) continue;
				free(buffer); close(fd); return 0;
			}
			if (got == 0) break;
			length += (size_t)got;
		}
		close(fd);
		buffer[length] = '\0';
		out->raw = buffer;
		out->heap = buffer;
		out->size = length;
		out->mapped = 0;
		out->fallback = FILELOAD_FALLBACK_NOT_REGULAR;
		return 1;
	}

	{
		size_t size = (size_t)st.st_size;
		if (size == 0) {
			char* empty = (char*)calloc(1, 1);
			close(fd);
			if (!empty) return 0;
			out->raw = empty;
			out->heap = empty;
			out->size = 0;
			out->mapped = 0;
			out->fallback = FILELOAD_FALLBACK_EMPTY;
			return 1;
		}
		if (opts.force_heap) {
			char* buffer = read_fd_all(fd, size, &size);
			close(fd);
			if (!buffer) return 0;
			out->raw = buffer;
			out->heap = buffer;
			out->size = size;
			out->mapped = 0;
			out->fallback = FILELOAD_FALLBACK_BELOW_THRESHOLD;
			return 1;
		}
		if (opts.mmap_threshold == 0) {
			char* buffer = read_fd_all(fd, size, &size);
			close(fd);
			if (!buffer) return 0;
			out->raw = buffer;
			out->heap = buffer;
			out->size = size;
			out->mapped = 0;
			out->fallback = FILELOAD_FALLBACK_DISABLED;
			return 1;
		}
		if (size >= opts.mmap_threshold && !opts.force_mmap_fail) {
#ifndef _WIN32
			void* map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
			if (map != MAP_FAILED) {
				close(fd);
				out->raw = (const char*)map;
				out->map_base = map;
				out->map_size = size;
				out->size = size;
				out->mapped = 1;
				out->fallback = FILELOAD_FALLBACK_NONE;
				return 1;
			}
#endif
			/* mmap failed: fall back to a plain read below. */
			{
				char* buffer = read_fd_all(fd, size, &size);
				close(fd);
				if (!buffer) return 0;
				out->raw = buffer;
				out->heap = buffer;
				out->size = size;
				out->mapped = 0;
				out->fallback = FILELOAD_FALLBACK_MMAP_FAILED;
				return 1;
			}
		}
		{
			char* buffer = read_fd_all(fd, size, &size);
			close(fd);
			if (!buffer) return 0;
			out->raw = buffer;
			out->heap = buffer;
			out->size = size;
			out->mapped = 0;
			out->fallback = (opts.force_mmap_fail && size >= opts.mmap_threshold)
				? FILELOAD_FALLBACK_MMAP_FAILED : FILELOAD_FALLBACK_BELOW_THRESHOLD;
			return 1;
		}
	}
}

void fileload_unload(LoadedFile* file) {
	if (!file) return;
	if (file->mapped && file->map_base) {
#ifndef _WIN32
		munmap(file->map_base, file->map_size);
#endif
	}
	free(file->heap);
	memset(file, 0, sizeof(*file));
}

char* fileload_take_text(LoadedFile* file) {
	char* result;
	if (!file) return NULL;
	if (file->heap) {
		/* Ownership moves to the caller; keep size/fallback for later queries. */
		result = file->heap;
		file->heap = NULL;
		file->raw = NULL;
		file->mapped = 0;
		file->map_base = NULL;
		file->map_size = 0;
		return result;
	}
	if (!file->raw) return NULL;
	result = (char*)malloc(file->size + 1);
	if (!result) return NULL;
	if (file->size) memcpy(result, file->raw, file->size);
	result[file->size] = '\0';
	return result;
}

int fileload_save_atomic(const char* path, const void* data, size_t size) {
	char tmp[4096];
	FILE* file;
	int fd;
	if (!path || !path[0]) return 0;
	if (snprintf(tmp, sizeof(tmp), "%s.tmp.%ld", path, (long)getpid()) >= (int)sizeof(tmp)) return 0;
	file = fopen(tmp, "wb");
	if (!file) return 0;
	if (size > 0 && fwrite(data, 1, size, file) != size) {
		fclose(file);
		remove(tmp);
		return 0;
	}
	if (fflush(file) != 0) {
		fclose(file);
		remove(tmp);
		return 0;
	}
	fd = fileno(file);
#ifdef _WIN32
	if (fd >= 0) _commit(fd);
#else
	if (fd >= 0) fsync(fd);
#endif
	if (fclose(file) != 0) {
		remove(tmp);
		return 0;
	}
#ifdef _WIN32
	if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING)) {
		remove(tmp);
		return 0;
	}
#else
	if (rename(tmp, path) != 0) {
		remove(tmp);
		return 0;
	}
#endif
	return 1;
}
