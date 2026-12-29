/*
 * Large file test: 100MB file loaded through mmap, opened in the app headless,
 * scrolled to the last line, edited, closed. Also checks the fallback path
 * (mmap failure -> heap read) on the same file.
 */
#include "test_util.h"
#include "app.h"

#include <time.h>
#include <unistd.h>

#define LARGE_LINES 1000000
#define LARGE_LINE_LEN 100

static double now_ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static int generate_large(const char* path) {
	FILE* f = fopen(path, "wb");
	char line[LARGE_LINE_LEN + 1];
	int i;
	if (!f) return 0;
	for (i = 0; i < LARGE_LINE_LEN; i++) line[i] = (char)('0' + (i % 10));
	line[LARGE_LINE_LEN] = '\n';
	for (i = 0; i < LARGE_LINES; i++) {
		if (fwrite(line, 1, sizeof(line), f) != sizeof(line)) {
			fclose(f);
			return 0;
		}
	}
	fclose(f);
	return 1;
}

int main(void) {
	char path[256];
	App app;
	Document* doc;
	double t0, t1;
	long long expected_size = (long long)LARGE_LINES * (LARGE_LINE_LEN + 1);
	snprintf(path, sizeof(path), "/tmp/raven-editor-large-%ld.txt", (long)getpid());
	remove(path);
	if (!generate_large(path)) {
		fprintf(stderr, "cannot generate large file\n");
		return 1;
	}
	if (!test_init_raven()) {
		fprintf(stderr, "cannot start Raven headless\n");
		return 1;
	}
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	/* default threshold is 16MB: the 101MB file is mapped */
	CHECK_INT(app.mmap_threshold, FILELOAD_DEFAULT_MMAP_THRESHOLD);

	t0 = now_ms();
	doc = app_open_path(&app, path);
	t1 = now_ms();
	printf("large file open (mmap, 101MB, %d lines): %.1f ms\n", LARGE_LINES, t1 - t0);
	CHECK(doc != NULL);
	if (!doc) {
		Rshutdown();
		remove(path);
		return test_report("test_largefile");
	}
	CHECK_INT(app.last_load_fallback, FILELOAD_FALLBACK_NONE);
	CHECK_INT(doc->eol, EOL_LF);
	CHECK_INT(bridge_line_count(&doc->bridge), LARGE_LINES + 1);
	CHECK_INT((int)bridge_line_length(&doc->bridge, 0), LARGE_LINE_LEN);
	CHECK_INT((int)bridge_line_length(&doc->bridge, LARGE_LINES - 1), LARGE_LINE_LEN);

	/* scroll to the last line and move the cursor there */
	t0 = now_ms();
	bridge_scroll_to_line(&doc->bridge, LARGE_LINES);
	bridge_set_cursor(&doc->bridge, (EdPos){ LARGE_LINES - 1, 0 });
	CHECK_INT(bridge_get_cursor(&doc->bridge).line, LARGE_LINES - 1);
	t1 = now_ms();
	printf("scroll to last line: %.2f ms\n", t1 - t0);

	/* edit at the end: the mapping itself is never written */
	bridge_insert(&doc->bridge, "END");
	CHECK_INT(bridge_line_length(&doc->bridge, LARGE_LINES - 1), LARGE_LINE_LEN + 3);
	CHECK_INT(doc->modified, 1);

	/* close the document (tab close frees the editor; headless discards changes) */
	t0 = now_ms();
	CHECK_INT(app_close_doc(&app, 0), 1);
	t1 = now_ms();
	printf("close document: %.2f ms\n", t1 - t0);
	CHECK_INT(app.doc_count, 1);
	CHECK_STR(Rtext_editor_get_text(app_active_doc(&app)->editor), "");

	/* fallback path: mmap failure -> heap read still opens the file */
	app.force_mmap_fail = 1;
	t0 = now_ms();
	doc = app_open_path(&app, path);
	t1 = now_ms();
	printf("large file open (heap fallback): %.1f ms\n", t1 - t0);
	CHECK(doc != NULL);
	CHECK_INT(app.last_load_fallback, FILELOAD_FALLBACK_MMAP_FAILED);
	CHECK_INT(bridge_line_count(&doc->bridge), LARGE_LINES + 1);
	CHECK_INT(app_close_doc(&app, app.active), 1);

	app_shutdown(&app);
	Rshutdown();
	remove(path);
	(void)expected_size;
	return test_report("test_largefile");
}
