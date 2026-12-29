/*
 * encoding.h - file encoding detection and conversion (UTF-8 / GBK / ANSI).
 *
 * Decoding follows the [editor] encoding setting:
 *   utf8 (default): valid UTF-8 is kept; anything else is tried as GBK;
 *                   if GBK conversion fails, ANSI (Latin-1) is the fallback.
 *   gbk:            GBK is tried first; failure falls back to ANSI.
 *   ansi:           ANSI (Latin-1) is used directly.
 * Decoding always returns UTF-8 (what the Raven editor works in); the
 * detected encoding is returned so saving writes the same encoding back.
 * GBK conversion uses glibc iconv (no third-party dependency).
 */
#ifndef RAVEN_EDITOR_ENCODING_H
#define RAVEN_EDITOR_ENCODING_H

#include <stddef.h>

typedef enum TextEncoding {
	ENC_UTF8 = 0,
	ENC_GBK = 1,
	ENC_ANSI = 2
} TextEncoding;

/* "UTF-8" / "GBK" / "ANSI" */
const char* encoding_name(TextEncoding encoding);
/* "utf8" / "gbk" / "ansi" (INI and settings dialog) */
const char* encoding_setting_name(TextEncoding encoding);
int encoding_from_string(const char* text, TextEncoding* out);
int encoding_is_valid_utf8(const char* data, size_t size);

/*
 * Converts raw file bytes to UTF-8 according to `setting`. Returns a malloc'd
 * NUL-terminated UTF-8 string (caller frees); out_encoding receives the
 * encoding that actually succeeded. Returns NULL only on allocation failure.
 */
char* encoding_decode(const char* data, size_t size, TextEncoding setting, TextEncoding* out_encoding, size_t* out_length);

/*
 * Converts UTF-8 text to `encoding` for saving. Characters that cannot be
 * represented are replaced by '?' (lossy, documented). Returns a malloc'd
 * NUL-terminated buffer; out_length excludes the terminator.
 */
char* encoding_encode(const char* utf8, size_t size, TextEncoding encoding, size_t* out_length);

#endif /* RAVEN_EDITOR_ENCODING_H */
