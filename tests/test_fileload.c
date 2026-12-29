/* fileload tests: mmap threshold, fallbacks, atomic save, EOL detection. */
#include "test_util.h"
#include "fileload.h"

#include <unistd.h>

static void make_path(char* out, size_t cap, const char* name) {
	snprintf(out, cap, "/tmp/raven-editor-fl-%ld-%s", (long)getpid(), name);
}

static int write_file(const char* path, const char* data, size_t size) {
	FILE* f = fopen(path, "wb");
	size_t written;
	if (!f) return 0;
	written = size ? fwrite(data, 1, size, f) : 0;
	fclose(f);
	return written == size;
}

static void test_eol(void) {
	CHECK_INT(fileload_detect_eol("", 0), EOL_LF);
	CHECK_INT(fileload_detect_eol("abc", 3), EOL_LF);
	CHECK_INT(fileload_detect_eol("a\nb\n", 4), EOL_LF);
	CHECK_INT(fileload_detect_eol("a\r\nb\r\n", 6), EOL_CRLF);
	CHECK_INT(fileload_detect_eol("a\r\nb\n", 5), EOL_MIXED);
	CHECK_INT(fileload_detect_eol("a\rb\r", 4), EOL_MIXED);
}

static void test_thresholds(void) {
	char path[256];
	char payload[101];
	LoadedFile lf;
	FileLoadOptions opts;
	int i;
	for (i = 0; i < 100; i++) payload[i] = (char)('a' + (i % 26));
	payload[100] = '\0';
	make_path(path, sizeof(path), "small.txt");
	remove(path);
	CHECK(write_file(path, payload, 100));

	/* default threshold (16MB): 100 bytes is loaded on the heap */
	CHECK_INT(fileload_load(path, NULL, &lf), 1);
	CHECK_INT(lf.mapped, 0);
	CHECK_INT(lf.fallback, FILELOAD_FALLBACK_BELOW_THRESHOLD);
	CHECK_INT((int)lf.size, 100);
	CHECK(lf.raw != NULL && memcmp(lf.raw, payload, 100) == 0);
	{
		char* text = fileload_take_text(&lf);
		CHECK(text != NULL && strcmp(text, payload) == 0);
		free(text);
	}
	fileload_unload(&lf);

	/* threshold 16: mapped read-only */
	memset(&opts, 0, sizeof(opts));
	opts.mmap_threshold = 16;
	CHECK_INT(fileload_load(path, &opts, &lf), 1);
	CHECK_INT(lf.mapped, 1);
	CHECK_INT(lf.fallback, FILELOAD_FALLBACK_NONE);
	CHECK_INT((int)lf.size, 100);
	CHECK(lf.raw != NULL && memcmp(lf.raw, payload, 100) == 0);
	{
		char* text = fileload_take_text(&lf);
		CHECK(text != NULL && strcmp(text, payload) == 0);
		free(text);
	}
	fileload_unload(&lf);

	/* force_heap: heap even above threshold */
	opts.force_heap = 1;
	CHECK_INT(fileload_load(path, &opts, &lf), 1);
	CHECK_INT(lf.mapped, 0);
	CHECK_INT(lf.fallback, FILELOAD_FALLBACK_BELOW_THRESHOLD);
	CHECK(lf.raw != NULL && memcmp(lf.raw, payload, 100) == 0);
	fileload_unload(&lf);

	/* simulated mmap failure: falls back to heap */
	opts.force_heap = 0;
	opts.force_mmap_fail = 1;
	CHECK_INT(fileload_load(path, &opts, &lf), 1);
	CHECK_INT(lf.mapped, 0);
	CHECK_INT(lf.fallback, FILELOAD_FALLBACK_MMAP_FAILED);
	CHECK(lf.raw != NULL && memcmp(lf.raw, payload, 100) == 0);
	{
		char* text = fileload_take_text(&lf);
		CHECK(text != NULL && strcmp(text, payload) == 0);
		free(text);
	}
	fileload_unload(&lf);

	/* threshold 0 disables mmap */
	memset(&opts, 0, sizeof(opts));
	opts.mmap_threshold = 0;
	CHECK_INT(fileload_load(path, &opts, &lf), 1);
	CHECK_INT(lf.mapped, 0);
	CHECK_INT(lf.fallback, FILELOAD_FALLBACK_DISABLED);
	fileload_unload(&lf);

	/* empty file */
	make_path(path, sizeof(path), "empty.txt");
	remove(path);
	CHECK(write_file(path, "", 0));
	CHECK_INT(fileload_load(path, NULL, &lf), 1);
	CHECK_INT((int)lf.size, 0);
	CHECK_INT(lf.fallback, FILELOAD_FALLBACK_EMPTY);
	{
		char* text = fileload_take_text(&lf);
		CHECK(text != NULL && strcmp(text, "") == 0);
		free(text);
	}
	fileload_unload(&lf);

	/* missing file */
	make_path(path, sizeof(path), "missing.txt");
	remove(path);
	CHECK_INT(fileload_load(path, NULL, &lf), 0);

	/* directory is not a regular file: fails cleanly or streams; here it must fail (read on dir returns EISDIR) */
	make_path(path, sizeof(path), "dir");
	CHECK_INT(fileload_load("/tmp", NULL, &lf), 0);
	remove(path);
}

static void test_atomic_save(void) {
	char path[256];
	char tmp_check[300];
	FILE* f;
	size_t size = 0;
	char* content;
	make_path(path, sizeof(path), "atomic.txt");
	remove(path);
	CHECK_INT(fileload_save_atomic(path, "first", 5), 1);
	CHECK_INT(fileload_save_atomic(path, "second-longer", 13), 1);
	content = (char*)malloc(64);
	CHECK(content != NULL);
	if (content) {
		FILE* rf = fopen(path, "rb");
		size = rf ? fread(content, 1, 63, rf) : 0;
		if (rf) fclose(rf);
		content[size] = '\0';
		CHECK_INT((int)size, 13);
		CHECK_STR(content, "second-longer");
		free(content);
	}
	snprintf(tmp_check, sizeof(tmp_check), "%s.tmp.%ld", path, (long)getpid());
	CHECK((f = fopen(tmp_check, "rb")) == NULL);
	remove(path);
}

int main(void) {
	test_eol();
	test_thresholds();
	test_atomic_save();
	return test_report("test_fileload");
}
