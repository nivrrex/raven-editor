/*
 * fileload.h - file loading with an mmap threshold and fallback.
 *
 * Policy (see docs/DECISIONS.md D-005):
 *   - Files >= threshold are mapped read-only (PROT_READ, MAP_PRIVATE). The
 *     mapping is used for scanning (EOL detection, find-in-files) and a
 *     NUL-terminated copy is handed to Raven's editor (Raven copies the text
 *     into its own line structure: the mapping itself is never written, which
 *     is copy-on-write semantics from the editor's point of view).
 *   - Files below the threshold, non-regular files, mmap failures and
 *     threshold == 0 use a plain heap read.
 *   - Saving writes a temporary file in the same directory and renames it
 *     over the target (atomic replace), never touching the mapping.
 */
#ifndef RAVEN_EDITOR_FILELOAD_H
#define RAVEN_EDITOR_FILELOAD_H

#include <stddef.h>

#define FILELOAD_DEFAULT_MMAP_THRESHOLD ((size_t)16u * 1024u * 1024u)

typedef enum EolMode {
	EOL_LF = 0,
	EOL_CRLF = 1,
	EOL_MIXED = 2
} EolMode;

typedef enum FileLoadFallback {
	FILELOAD_FALLBACK_NONE = 0,
	FILELOAD_FALLBACK_BELOW_THRESHOLD = 1,
	FILELOAD_FALLBACK_MMAP_FAILED = 2,
	FILELOAD_FALLBACK_NOT_REGULAR = 3,
	FILELOAD_FALLBACK_DISABLED = 4,
	FILELOAD_FALLBACK_EMPTY = 5
} FileLoadFallback;

typedef struct LoadedFile {
	/* Raw bytes: either the mmap region or the heap buffer (not NUL terminated when mapped). */
	const char* raw;
	size_t size;
	int mapped;
	FileLoadFallback fallback;
	void* map_base;
	size_t map_size;
	char* heap; /* owned heap buffer when !mapped */
} LoadedFile;

typedef struct FileLoadOptions {
	size_t mmap_threshold; /* 0 disables mmap */
	int force_heap;        /* test hook: never mmap */
	int force_mmap_fail;   /* test hook: pretend mmap failed */
} FileLoadOptions;

/* Loads a file. Returns 1 on success, 0 on failure (out is zeroed on failure). */
int fileload_load(const char* path, const FileLoadOptions* options, LoadedFile* out);
void fileload_unload(LoadedFile* file);
/*
 * Returns a NUL-terminated copy of the loaded bytes owned by the caller
 * (free with free()). For heap loads ownership of the heap buffer moves to
 * the caller and the LoadedFile keeps only its size/fallback fields.
 */
char* fileload_take_text(LoadedFile* file);

/* Atomic write: temp file in the same directory + rename. Returns 1 on success. */
int fileload_save_atomic(const char* path, const void* data, size_t size);

/* Counts CRLF / LF / CR and returns LF, CRLF or MIXED (ties go to LF). */
EolMode fileload_detect_eol(const char* data, size_t size);

#endif /* RAVEN_EDITOR_FILELOAD_H */
