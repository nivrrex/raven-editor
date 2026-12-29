/* Find in files tests: buffer scanning, differential memmem vs StringZilla, dir scan, app action. */
#include "test_util.h"
#include "app.h"
#include "findfiles.h"

#include <unistd.h>
#include <sys/stat.h>

static void test_buffer(void) {
	const char* text = "abc abc abc\nxyzabc\n";
	const char* big = "aaaaaaaaaa";
	CHECK_INT(findfiles_scan_buffer(text, strlen(text), "abc", 3, 0), 4);
	CHECK_INT(findfiles_scan_buffer(text, strlen(text), "nothere", 7, 0), 0);
	CHECK_INT(findfiles_scan_buffer(text, strlen(text), "", 0, 0), 0);
	CHECK_INT(findfiles_scan_buffer(NULL, 0, "abc", 3, 0), 0);
	/* non-overlapping matches */
	CHECK_INT(findfiles_scan_buffer(big, 10, "aa", 2, 0), 5);
	CHECK_INT(findfiles_scan_buffer(big, 10, "aaa", 3, 0), 3);
	/* binary-safe (NUL inside the haystack) */
	{
		const char bin[] = { 'a', 'b', '\0', 'a', 'b', '\0', 'x' };
		CHECK_INT(findfiles_scan_buffer(bin, sizeof(bin), "ab", 2, 0), 2);
	}
	CHECK_INT(findfiles_stringzilla_available(), findfiles_stringzilla_available() ? 1 : 0);
	CHECK_STR(findfiles_backend_name(0), "memmem");
	if (findfiles_stringzilla_available()) {
		/* differential: both backends must count the same */
		char buf[8192];
		unsigned int seed = 7;
		int i;
		for (i = 0; i < (int)sizeof(buf); i++) {
			seed = seed * 1103515245u + 12345u;
			buf[i] = (char)('a' + ((seed >> 16) % 3));
		}
		CHECK_INT(findfiles_scan_buffer(buf, sizeof(buf), "abc", 3, 1), findfiles_scan_buffer(buf, sizeof(buf), "abc", 3, 0));
		CHECK_INT(findfiles_scan_buffer(buf, sizeof(buf), "cba", 3, 1), findfiles_scan_buffer(buf, sizeof(buf), "cba", 3, 0));
		CHECK_INT(findfiles_scan_buffer(buf, sizeof(buf), "zzzz", 4, 1), 0);
		CHECK_STR(findfiles_backend_name(1), "StringZilla");
	}
}

static void test_dir_and_app(void) {
	char dir[256], f1[300], f2[300], hidden[320];
	FILE* f;
	FindFilesResult res;
	App app;
	long long matches = 0;

	snprintf(dir, sizeof(dir), "/tmp/raven-editor-ff-%ld", (long)getpid());
	mkdir(dir, 0700);
	snprintf(f1, sizeof(f1), "%s/a.txt", dir);
	snprintf(f2, sizeof(f2), "%s/b.txt", dir);
	snprintf(hidden, sizeof(hidden), "%s/.hidden.txt", dir);
	f = fopen(f1, "wb");
	CHECK(f != NULL);
	if (f) { fputs("needle one needle\n", f); fclose(f); }
	f = fopen(f2, "wb");
	CHECK(f != NULL);
	if (f) { fputs("nothing here\nneedle\n", f); fclose(f); }
	f = fopen(hidden, "wb");
	CHECK(f != NULL);
	if (f) { fputs("needle\n", f); fclose(f); }

	CHECK_INT(findfiles_scan_file(f1, "needle", 0, &matches), 1);
	CHECK_INT((int)matches, 2);
	CHECK_INT(findfiles_scan_file(f1, "needle", 1, &matches), 1);
	CHECK_INT((int)matches, 2);
	CHECK_INT(findfiles_scan_file("/tmp/definitely-missing-ff-file", "x", 0, &matches), 0);

	CHECK_INT(findfiles_scan_dir(dir, "needle", 0, 0, &res), 1);
	CHECK_INT(res.files_scanned, 2); /* hidden file skipped */
	CHECK_INT(res.files_with_matches, 2);
	CHECK_INT((int)res.matches, 3);
	CHECK_INT(findfiles_scan_dir(dir, "needle", 1, 0, &res), 1);
	CHECK_INT(res.files_scanned, 2);
	CHECK_INT((int)res.matches, 3);
	/* max file size filter: 1 byte skips both files */
	CHECK_INT(findfiles_scan_dir(dir, "needle", 0, 1, &res), 1);
	CHECK_INT(res.files_scanned, 0);
	CHECK_INT(findfiles_scan_dir("/tmp/definitely-missing-ff-dir", "x", 0, 0, &res), 0);

	/* app action */
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	CHECK_INT(app_find_in_files(&app, dir, "needle", &res), 1);
	CHECK_INT((int)res.matches, 3);
	CHECK(strstr(app.message, "Find in files: 3 matches") != NULL);
	CHECK(strstr(app.message, "memmem") != NULL);
	app.settings.enable_stringzilla = 1;
	CHECK_INT(app_find_in_files(&app, dir, "needle", &res), 1);
	CHECK_INT((int)res.matches, 3);
	if (findfiles_stringzilla_available()) CHECK(strstr(app.message, "StringZilla") != NULL);
	app_shutdown(&app);

	remove(f1);
	remove(f2);
	remove(hidden);
	rmdir(dir);
}

int main(void) {
	test_buffer();
	if (!test_init_raven()) {
		fprintf(stderr, "cannot start Raven headless\n");
		return 1;
	}
	test_dir_and_app();
	Rshutdown();
	return test_report("test_findfiles");
}
