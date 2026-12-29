/*
 * encoding.c - UTF-8 validation, GBK via iconv, ANSI (Latin-1) fallback.
 */
#include "encoding.h"
#include <stdint.h>

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <iconv.h>
#else
#include <windows.h>
#endif

const char* encoding_name(TextEncoding encoding) {
	switch (encoding) {
		case ENC_GBK: return "GBK";
		case ENC_ANSI: return "ANSI";
		default: return "UTF-8";
	}
}

const char* encoding_setting_name(TextEncoding encoding) {
	switch (encoding) {
		case ENC_GBK: return "gbk";
		case ENC_ANSI: return "ansi";
		default: return "utf8";
	}
}

int encoding_from_string(const char* text, TextEncoding* out) {
	if (!text || !out) return 0;
	if (strcmp(text, "utf8") == 0 || strcmp(text, "utf-8") == 0 || strcmp(text, "UTF-8") == 0) { *out = ENC_UTF8; return 1; }
	if (strcmp(text, "gbk") == 0 || strcmp(text, "GBK") == 0) { *out = ENC_GBK; return 1; }
	if (strcmp(text, "ansi") == 0 || strcmp(text, "ANSI") == 0) { *out = ENC_ANSI; return 1; }
	return 0;
}

int encoding_is_valid_utf8(const char* data, size_t size) {
	const unsigned char* p = (const unsigned char*)data;
	size_t i = 0;
	if (!data) return size == 0;
	/* ASCII fast path: check eight bytes at a time for high bits. */
	while (i + 8 <= size) {
		uint64_t word;
		memcpy(&word, p + i, 8);
		if (word & UINT64_C(0x8080808080808080)) break;
		i += 8;
	}
	while (i < size && p[i] < 0x80) i++;
	while (i < size) {
		unsigned char c = p[i];
		size_t need, k;
		unsigned int cp;
		if (c < 0x80) { i++; continue; }
		if (c >= 0xC2 && c <= 0xDF) { need = 1; cp = (unsigned int)(c & 0x1F); }
		else if (c >= 0xE0 && c <= 0xEF) { need = 2; cp = (unsigned int)(c & 0x0F); }
		else if (c >= 0xF0 && c <= 0xF4) { need = 3; cp = (unsigned int)(c & 0x07); }
		else return 0;
		if (i + need >= size) return 0;
		for (k = 1; k <= need; k++) {
			unsigned char cc = p[i + k];
			if ((cc & 0xC0) != 0x80) return 0;
			cp = (cp << 6) | (unsigned int)(cc & 0x3F);
		}
		if (need == 2 && cp < 0x800) return 0;
		if (need == 3 && cp < 0x10000) return 0;
		if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;
		i += need + 1;
	}
	return 1;
}

static char* copy_bytes_as_c_string(const char* data, size_t size, size_t* out_length) {
	char* out = (char*)malloc(size + 1);
	if (!out) return NULL;
	if (size) memcpy(out, data, size);
	out[size] = '\0';
	if (out_length) *out_length = size;
	return out;
}

/* Length in bytes of a UTF-8 sequence starting at p (1..4), clamped to remaining. */
static size_t utf8_seq_at(const unsigned char* p, size_t remaining) {
	unsigned char c = p[0];
	size_t need = 1;
	if (c >= 0xF0) need = 4;
	else if (c >= 0xE0) need = 3;
	else if (c >= 0xC0) need = 2;
	if (need > remaining) need = remaining;
	return need;
}

/* ANSI fallback: Latin-1 (each byte 0x80..0xFF becomes U+0080..U+00FF). */
static char* ansi_decode(const char* data, size_t size, size_t* out_length) {
	char* out = (char*)malloc(size * 2 + 1);
	size_t i, at = 0;
	if (!out) return NULL;
	for (i = 0; i < size; i++) {
		unsigned char c = (unsigned char)data[i];
		if (c < 0x80) {
			out[at++] = (char)c;
		} else {
			out[at++] = (char)(0xC0 | (c >> 6));
			out[at++] = (char)(0x80 | (c & 0x3F));
		}
	}
	out[at] = '\0';
	if (out_length) *out_length = at;
	return out;
}

static char* ansi_encode(const char* utf8, size_t size, size_t* out_length) {
	char* out = (char*)malloc(size + 1);
	size_t i = 0, at = 0;
	if (!out) return NULL;
	while (i < size) {
		unsigned char c = (unsigned char)utf8[i];
		if (c < 0x80) {
			out[at++] = (char)c;
			i++;
		} else if ((c & 0xE0) == 0xC0 && i + 1 < size && (((unsigned char)utf8[i + 1]) & 0xC0) == 0x80) {
			unsigned int cp = ((unsigned int)(c & 0x1F) << 6) | ((unsigned char)utf8[i + 1] & 0x3F);
			out[at++] = cp <= 0xFF ? (char)cp : '?';
			i += 2;
		} else {
			size_t step = utf8_seq_at((const unsigned char*)utf8 + i, size - i);
			out[at++] = '?';
			i += step;
		}
	}
	out[at] = '\0';
	if (out_length) *out_length = at;
	return out;
}

#ifndef _WIN32
/*
 * iconv conversion. strict=1 returns NULL on any invalid sequence;
 * strict=0 replaces an unconvertible UTF-8 code point by '?'.
 */
static char* iconv_convert(const char* to, const char* from, const char* input, size_t in_len, int strict, size_t* out_length) {
	iconv_t cd;
	char* out;
	size_t cap, used, in_left;
	char* in_ptr;
	char* out_ptr;
	size_t out_left;
	cd = iconv_open(to, from);
	if (cd == (iconv_t)-1) return NULL;
	cap = in_len * 2 + 32;
	out = (char*)malloc(cap + 1);
	if (!out) {
		iconv_close(cd);
		return NULL;
	}
	in_left = in_len;
	in_ptr = (char*)input;
	used = 0;
	out_ptr = out;
	out_left = cap;
	for (;;) {
		size_t res = iconv(cd, &in_ptr, &in_left, &out_ptr, &out_left);
		used = (size_t)(out_ptr - out);
		if (res != (size_t)-1) break;
		if (errno == E2BIG) {
			size_t new_cap = cap * 2 + 32;
			char* grown = (char*)realloc(out, new_cap + 1);
			if (!grown) {
				free(out);
				iconv_close(cd);
				return NULL;
			}
			out = grown;
			cap = new_cap;
			out_ptr = out + used;
			out_left = cap - used;
			continue;
		}
		if (errno == EILSEQ || errno == EINVAL) {
			if (strict) {
				free(out);
				iconv_close(cd);
				return NULL;
			}
			/* replace the offending character with '?' and skip one input character */
			if (in_left > 0) {
				size_t step = 1;
				if (strcmp(from, "UTF-8") == 0) step = utf8_seq_at((const unsigned char*)in_ptr, in_left);
				in_ptr += step;
				in_left -= step;
			} else {
				break;
			}
			if (out_left < 1) {
				size_t new_cap = cap * 2 + 32;
				char* grown = (char*)realloc(out, new_cap + 1);
				if (!grown) {
					free(out);
					iconv_close(cd);
					return NULL;
				}
				out = grown;
				cap = new_cap;
				out_ptr = out + used;
				out_left = cap - used;
			}
			*out_ptr++ = '?';
			out_left--;
			continue;
		}
		free(out);
		iconv_close(cd);
		return NULL;
	}
	/* flush stateful encodings (no-op for GBK) */
	for (;;) {
		size_t res = iconv(cd, NULL, NULL, &out_ptr, &out_left);
		used = (size_t)(out_ptr - out);
		if (res != (size_t)-1 || errno != E2BIG) break;
		{
			size_t new_cap = cap * 2 + 32;
			char* grown = (char*)realloc(out, new_cap + 1);
			if (!grown) {
				free(out);
				iconv_close(cd);
				return NULL;
			}
			out = grown;
			cap = new_cap;
			out_ptr = out + used;
			out_left = cap - used;
		}
	}
	used = (size_t)(out_ptr - out);
	out[used] = '\0';
	iconv_close(cd);
	if (out_length) *out_length = used;
	return out;
}
#endif

static char* gbk_decode(const char* data, size_t size, size_t* out_length) {
#ifndef _WIN32
	return iconv_convert("UTF-8", "GBK", data, size, 1, out_length);
#else
	/* Windows: use the GBK code page (936). */
	{
		int wlen, ulen;
		wchar_t* wbuf;
		char* out;
		if (size > 0x7FFFFFFF) return NULL;
		wlen = MultiByteToWideChar(936, MB_ERR_INVALID_CHARS, data, (int)size, NULL, 0);
		if (wlen <= 0) return NULL;
		wbuf = (wchar_t*)malloc(sizeof(wchar_t) * (size_t)wlen);
		if (!wbuf) return NULL;
		if (MultiByteToWideChar(936, MB_ERR_INVALID_CHARS, data, (int)size, wbuf, wlen) <= 0) {
			free(wbuf);
			return NULL;
		}
		ulen = WideCharToMultiByte(CP_UTF8, 0, wbuf, wlen, NULL, 0, NULL, NULL);
		if (ulen <= 0) {
			free(wbuf);
			return NULL;
		}
		out = (char*)malloc((size_t)ulen + 1);
		if (!out) {
			free(wbuf);
			return NULL;
		}
		WideCharToMultiByte(CP_UTF8, 0, wbuf, wlen, out, ulen, NULL, NULL);
		out[ulen] = '\0';
		free(wbuf);
		if (out_length) *out_length = (size_t)ulen;
		return out;
	}
#endif
}

static char* gbk_encode(const char* utf8, size_t size, size_t* out_length) {
#ifndef _WIN32
	return iconv_convert("GBK", "UTF-8", utf8, size, 0, out_length);
#else
	{
		int wlen, ulen;
		wchar_t* wbuf;
		char* out;
		if (size > 0x7FFFFFFF) return NULL;
		wlen = MultiByteToWideChar(CP_UTF8, 0, utf8, (int)size, NULL, 0);
		if (wlen <= 0) return NULL;
		wbuf = (wchar_t*)malloc(sizeof(wchar_t) * (size_t)wlen);
		if (!wbuf) return NULL;
		if (MultiByteToWideChar(CP_UTF8, 0, utf8, (int)size, wbuf, wlen) <= 0) {
			free(wbuf);
			return NULL;
		}
		ulen = WideCharToMultiByte(936, 0, wbuf, wlen, NULL, 0, NULL, NULL);
		if (ulen <= 0) {
			free(wbuf);
			return NULL;
		}
		out = (char*)malloc((size_t)ulen + 1);
		if (!out) {
			free(wbuf);
			return NULL;
		}
		WideCharToMultiByte(936, 0, wbuf, wlen, out, ulen, NULL, NULL);
		out[ulen] = '\0';
		free(wbuf);
		if (out_length) *out_length = (size_t)ulen;
		return out;
	}
#endif
}

char* encoding_decode(const char* data, size_t size, TextEncoding setting, TextEncoding* out_encoding, size_t* out_length) {
	char* result;
	if (out_encoding) *out_encoding = ENC_UTF8;
	if (out_length) *out_length = 0;
	if (!data) return copy_bytes_as_c_string("", 0, out_length);
	if (setting == ENC_UTF8) {
		if (encoding_is_valid_utf8(data, size)) {
			if (out_encoding) *out_encoding = ENC_UTF8;
			return copy_bytes_as_c_string(data, size, out_length);
		}
		/* not valid UTF-8: try GBK, then ANSI */
		result = gbk_decode(data, size, out_length);
		if (result) {
			if (out_encoding) *out_encoding = ENC_GBK;
			return result;
		}
		if (out_encoding) *out_encoding = ENC_ANSI;
		return ansi_decode(data, size, out_length);
	}
	if (setting == ENC_GBK) {
		result = gbk_decode(data, size, out_length);
		if (result) {
			if (out_encoding) *out_encoding = ENC_GBK;
			return result;
		}
		if (out_encoding) *out_encoding = ENC_ANSI;
		return ansi_decode(data, size, out_length);
	}
	if (out_encoding) *out_encoding = ENC_ANSI;
	return ansi_decode(data, size, out_length);
}

char* encoding_encode(const char* utf8, size_t size, TextEncoding encoding, size_t* out_length) {
	if (out_length) *out_length = 0;
	if (!utf8) return copy_bytes_as_c_string("", 0, out_length);
	if (encoding == ENC_UTF8) return copy_bytes_as_c_string(utf8, size, out_length);
	if (encoding == ENC_GBK) return gbk_encode(utf8, size, out_length);
	return ansi_encode(utf8, size, out_length);
}
