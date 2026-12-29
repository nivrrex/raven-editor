/* Encoding tests: UTF-8 validation, GBK via iconv, ANSI fallback, app load/save roundtrip. */
#include "test_util.h"
#include "app.h"
#include "encoding.h"

#include <unistd.h>

/* "中文测试" in GBK */
static const unsigned char GBK_ZHONGWEN_CESHI[] = { 0xD6, 0xD0, 0xCE, 0xC4, 0xB2, 0xE2, 0xCA, 0xD4 };
static const char UTF8_ZHONGWEN_CESHI[] = "\xE4\xB8\xAD\xE6\x96\x87\xE6\xB5\x8B\xE8\xAF\x95";
static const char UTF8_ZHONGWEN_CESHI_NL[] = "\xE4\xB8\xAD\xE6\x96\x87\xE6\xB5\x8B\xE8\xAF\x95\n";

static int write_bytes(const char* path, const void* data, size_t size) {
	FILE* f = fopen(path, "wb");
	size_t written;
	if (!f) return 0;
	written = size ? fwrite(data, 1, size, f) : 0;
	fclose(f);
	return written == size;
}

static int read_bytes(const char* path, char* out, size_t cap, size_t* out_size) {
	FILE* f = fopen(path, "rb");
	size_t got;
	if (!f) return 0;
	got = fread(out, 1, cap, f);
	fclose(f);
	if (out_size) *out_size = got;
	return 1;
}

static void test_utf8_validation(void) {
	CHECK_INT(encoding_is_valid_utf8("", 0), 1);
	CHECK_INT(encoding_is_valid_utf8("hello", 5), 1);
	CHECK_INT(encoding_is_valid_utf8(UTF8_ZHONGWEN_CESHI, strlen(UTF8_ZHONGWEN_CESHI)), 1);
	CHECK_INT(encoding_is_valid_utf8("\xF0\x9F\x98\x80", 4), 1); /* emoji */
	CHECK_INT(encoding_is_valid_utf8("\xE9", 1), 0);             /* lone continuation-ish lead */
	CHECK_INT(encoding_is_valid_utf8("\xC0\xAF", 2), 0);         /* overlong */
	CHECK_INT(encoding_is_valid_utf8("\xE4\xB8", 2), 0);         /* truncated */
	CHECK_INT(encoding_is_valid_utf8("\xED\xA0\x80", 3), 0);     /* surrogate */
	CHECK_INT(encoding_is_valid_utf8("\xF5\x80\x80\x80", 4), 0); /* > U+10FFFF */
	CHECK_INT(encoding_is_valid_utf8((const char*)GBK_ZHONGWEN_CESHI, sizeof(GBK_ZHONGWEN_CESHI)), 0);
}

static void test_names(void) {
	TextEncoding enc = ENC_UTF8;
	CHECK_STR(encoding_name(ENC_UTF8), "UTF-8");
	CHECK_STR(encoding_name(ENC_GBK), "GBK");
	CHECK_STR(encoding_name(ENC_ANSI), "ANSI");
	CHECK_STR(encoding_setting_name(ENC_UTF8), "utf8");
	CHECK_STR(encoding_setting_name(ENC_GBK), "gbk");
	CHECK_STR(encoding_setting_name(ENC_ANSI), "ansi");
	CHECK_INT(encoding_from_string("utf8", &enc), 1); CHECK_INT(enc, ENC_UTF8);
	CHECK_INT(encoding_from_string("gbk", &enc), 1); CHECK_INT(enc, ENC_GBK);
	CHECK_INT(encoding_from_string("ansi", &enc), 1); CHECK_INT(enc, ENC_ANSI);
	CHECK_INT(encoding_from_string("latin1", &enc), 0);
}

static void test_decode_encode(void) {
	TextEncoding detected = ENC_UTF8;
	size_t length = 0;
	char* text;

	/* valid UTF-8 stays UTF-8 by default */
	text = encoding_decode(UTF8_ZHONGWEN_CESHI, strlen(UTF8_ZHONGWEN_CESHI), ENC_UTF8, &detected, &length);
	CHECK_STR(text, UTF8_ZHONGWEN_CESHI);
	CHECK_INT(detected, ENC_UTF8);
	CHECK_INT((int)length, (int)strlen(UTF8_ZHONGWEN_CESHI));
	free(text);

	/* default setting: invalid UTF-8 -> GBK */
	text = encoding_decode((const char*)GBK_ZHONGWEN_CESHI, sizeof(GBK_ZHONGWEN_CESHI), ENC_UTF8, &detected, &length);
	CHECK_STR(text, UTF8_ZHONGWEN_CESHI);
	CHECK_INT(detected, ENC_GBK);
	free(text);

	/* explicit GBK setting */
	text = encoding_decode((const char*)GBK_ZHONGWEN_CESHI, sizeof(GBK_ZHONGWEN_CESHI), ENC_GBK, &detected, &length);
	CHECK_STR(text, UTF8_ZHONGWEN_CESHI);
	CHECK_INT(detected, ENC_GBK);
	free(text);

	/* invalid GBK -> ANSI fallback (Latin-1): 0xE9 -> U+00E9 (é) */
	{
		const char ansi[] = "caf\xE9";
		text = encoding_decode(ansi, 4, ENC_UTF8, &detected, &length);
		CHECK_STR(text, "caf\xC3\xA9");
		CHECK_INT(detected, ENC_ANSI);
		free(text);
		text = encoding_decode(ansi, 4, ENC_ANSI, &detected, &length);
		CHECK_STR(text, "caf\xC3\xA9");
		CHECK_INT(detected, ENC_ANSI);
		free(text);
		/* mixed ASCII and high byte, also as GBK setting (invalid pair -> ANSI) */
		text = encoding_decode(ansi, 4, ENC_GBK, &detected, &length);
		CHECK_STR(text, "caf\xC3\xA9");
		CHECK_INT(detected, ENC_ANSI);
		free(text);
	}

	/* encode: UTF-8 -> GBK bytes */
	{
		char* bytes = encoding_encode(UTF8_ZHONGWEN_CESHI, strlen(UTF8_ZHONGWEN_CESHI), ENC_GBK, &length);
		CHECK(bytes != NULL);
		CHECK_INT((int)length, (int)sizeof(GBK_ZHONGWEN_CESHI));
		CHECK(bytes && memcmp(bytes, GBK_ZHONGWEN_CESHI, sizeof(GBK_ZHONGWEN_CESHI)) == 0);
		free(bytes);
	}
	/* encode: UTF-8 -> ANSI (é fits; CJK becomes '?') */
	{
		char* bytes = encoding_encode("caf\xC3\xA9", 5, ENC_ANSI, &length);
		CHECK(bytes != NULL);
		CHECK_INT((int)length, 4);
		CHECK(bytes && memcmp(bytes, "caf\xE9", 4) == 0);
		free(bytes);
		bytes = encoding_encode("\xE4\xB8\xAD", 3, ENC_ANSI, &length);
		CHECK(bytes != NULL);
		CHECK_STR(bytes, "?");
		free(bytes);
	}
	/* encode: UTF-8 copy */
	{
		char* bytes = encoding_encode("abc", 3, ENC_UTF8, &length);
		CHECK_STR(bytes, "abc");
		CHECK_INT((int)length, 3);
		free(bytes);
	}
}

static void test_app_io(void) {
	App app;
	Document* doc;
	char path[256];
	size_t size = 0;
	char buffer[256];

	snprintf(path, sizeof(path), "/tmp/raven-editor-enc-%ld.txt", (long)getpid());
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	/* defaults: encoding utf8, language auto, theme auto, font size 13 */
	CHECK_INT(app.settings.encoding, ENC_UTF8);
	CHECK_INT(app.settings.theme, 0);
	CHECK_INT(app.settings.font_size, 13);
	CHECK_INT(app.settings.language, 0);

	/* ---- GBK file with default UTF-8 setting: falls back to GBK ---- */
	{
		char raw[sizeof(GBK_ZHONGWEN_CESHI) + 1];
		memcpy(raw, GBK_ZHONGWEN_CESHI, sizeof(GBK_ZHONGWEN_CESHI));
		raw[sizeof(GBK_ZHONGWEN_CESHI)] = '\n';
		CHECK(write_bytes(path, raw, sizeof(raw)));
		doc = app_open_path(&app, path);
		CHECK(doc != NULL);
		CHECK_STR(Rtext_editor_get_text(doc->editor), UTF8_ZHONGWEN_CESHI_NL);
		CHECK_INT(doc->encoding, ENC_GBK);
		/* save writes GBK back */
		bridge_insert(&doc->bridge, "!");
		CHECK_INT(app_save_document(&app, doc, 0, NULL), 1);
		CHECK(read_bytes(path, buffer, sizeof(buffer), &size));
		CHECK_INT((int)size, (int)sizeof(raw) + 1);
		/* set_text puts the cursor at (0,0), so "!" is inserted at the start */
		CHECK(buffer[0] == '!');
		CHECK(memcmp(buffer + 1, raw, sizeof(raw)) == 0);
		CHECK_INT(app_close_doc(&app, app.active), 1);
	}

	/* ---- UTF-8 Chinese file ---- */
	{
		char raw[64];
		size_t n = strlen(UTF8_ZHONGWEN_CESHI);
		memcpy(raw, UTF8_ZHONGWEN_CESHI, n);
		raw[n++] = '\n';
		CHECK(write_bytes(path, raw, n));
		doc = app_open_path(&app, path);
		CHECK(doc != NULL);
		CHECK_STR(Rtext_editor_get_text(doc->editor), UTF8_ZHONGWEN_CESHI_NL);
		CHECK_INT(doc->encoding, ENC_UTF8);
		CHECK_INT(app_save_document(&app, doc, 0, NULL), 1);
		CHECK(read_bytes(path, buffer, sizeof(buffer), &size));
		CHECK_INT((int)size, (int)n);
		CHECK(memcmp(buffer, raw, n) == 0);
		CHECK_INT(app_close_doc(&app, app.active), 1);
	}

	/* ---- ANSI (Latin-1) file: invalid UTF-8 and invalid GBK ---- */
	{
		const char raw[] = "caf\xE9\n";
		CHECK(write_bytes(path, raw, 5));
		doc = app_open_path(&app, path);
		CHECK(doc != NULL);
		CHECK_STR(Rtext_editor_get_text(doc->editor), "caf\xC3\xA9\n");
		CHECK_INT(doc->encoding, ENC_ANSI);
		CHECK_INT(app_save_document(&app, doc, 0, NULL), 1);
		CHECK(read_bytes(path, buffer, sizeof(buffer), &size));
		CHECK_INT((int)size, 5);
		CHECK(memcmp(buffer, raw, 5) == 0);
		CHECK_INT(app_close_doc(&app, app.active), 1);
	}

	/* ---- GBK + CRLF combined ---- */
	{
		char raw[sizeof(GBK_ZHONGWEN_CESHI) + 2];
		memcpy(raw, GBK_ZHONGWEN_CESHI, sizeof(GBK_ZHONGWEN_CESHI));
		raw[sizeof(GBK_ZHONGWEN_CESHI)] = '\r';
		raw[sizeof(GBK_ZHONGWEN_CESHI) + 1] = '\n';
		CHECK(write_bytes(path, raw, sizeof(raw)));
		doc = app_open_path(&app, path);
		CHECK(doc != NULL);
		CHECK_STR(Rtext_editor_get_text(doc->editor), UTF8_ZHONGWEN_CESHI_NL);
		CHECK_INT(doc->encoding, ENC_GBK);
		CHECK_INT(doc->eol, EOL_CRLF);
		CHECK_INT(app_save_document(&app, doc, 0, NULL), 1);
		CHECK(read_bytes(path, buffer, sizeof(buffer), &size));
		CHECK_INT((int)size, (int)sizeof(raw));
		CHECK(memcmp(buffer, raw, sizeof(raw)) == 0);
		CHECK_INT(app_close_doc(&app, app.active), 1);
	}

	/* ---- encoding setting GBK: new documents are saved as GBK ---- */
	app.settings.encoding = ENC_GBK;
	app_apply_settings(&app);
	doc = app_new_tab(&app, "new");
	CHECK_INT(doc->encoding, ENC_GBK);
	bridge_insert(&doc->bridge, UTF8_ZHONGWEN_CESHI);
	CHECK_INT(app_save_document(&app, doc, 1, path), 1);
	CHECK(read_bytes(path, buffer, sizeof(buffer), &size));
	CHECK_INT((int)size, (int)sizeof(GBK_ZHONGWEN_CESHI));
	CHECK(memcmp(buffer, GBK_ZHONGWEN_CESHI, sizeof(GBK_ZHONGWEN_CESHI)) == 0);
	app_shutdown(&app);
	remove(path);
}

int main(void) {
	test_utf8_validation();
	test_names();
	test_decode_encode();
	if (!test_init_raven()) {
		fprintf(stderr, "cannot start Raven headless\n");
		return 1;
	}
	test_app_io();
	Rshutdown();
	return test_report("test_encoding");
}
