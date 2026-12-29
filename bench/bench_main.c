/*
 * bench_main.c - performance baseline for raven-editor (headless, null backend).
 *
 * Prints machine-readable lines: BENCH key=value.
 * Run with: RAVEN_BACKEND=null ./raven-editor-bench
 */
#define _POSIX_C_SOURCE 200809L

#include <Raven.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "app.h"
#include "editor_bridge.h"
#include "findfiles.h"
#include "fileload.h"

#ifdef RAVEN_EDITOR_HAVE_MIMALLOC
#if RAVEN_EDITOR_HAVE_MIMALLOC
#include <mimalloc.h>
#define BENCH_HAVE_MI 1
#endif
#endif
#ifndef BENCH_HAVE_MI
#define BENCH_HAVE_MI 0
#endif

static double now_ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static int cmp_double(const void* a, const void* b) {
	double da = *(const double*)a, db = *(const double*)b;
	return da < db ? -1 : (da > db ? 1 : 0);
}

static void on_error(RError code, RSeverity severity, const char* detail) {
	fprintf(stderr, "[Raven] %s (%s): %s\n", Rerror_to_string(code), Rseverity_to_string(severity), detail ? detail : "");
}

static int write_small_file(const char* path) {
	FILE* f = fopen(path, "wb");
	int i;
	if (!f) return 0;
	for (i = 0; i < 400; i++) {
		fprintf(f, "line %04d: the quick brown fox jumps over the lazy dog 0123456789\n", i);
	}
	fclose(f);
	return 1;
}

static int write_large_file(const char* path) {
	FILE* f = fopen(path, "wb");
	char line[101];
	int i;
	if (!f) return 0;
	for (i = 0; i < 100; i++) line[i] = (char)('0' + (i % 10));
	line[100] = '\n';
	for (i = 0; i < 1000000; i++) {
		if (fwrite(line, 1, sizeof(line), f) != sizeof(line)) {
			fclose(f);
			return 0;
		}
	}
	fclose(f);
	return 1;
}

static void bench_malloc_loop(void) {
	enum { ROUNDS = 200, BLOCK_COUNT = 4096 };
	void* blocks[BLOCK_COUNT];
	unsigned int seed = 12345;
	double t0, t1;
	int r, i;
	t0 = now_ms();
	for (r = 0; r < ROUNDS; r++) {
		for (i = 0; i < BLOCK_COUNT; i++) {
			size_t size;
			seed = seed * 1103515245u + 12345u;
			size = 128 + ((seed >> 16) % 384);
			blocks[i] = malloc(size);
			if (blocks[i]) ((volatile char*)blocks[i])[0] = (char)i;
		}
		for (i = 0; i < BLOCK_COUNT; i++) free(blocks[i]);
	}
	t1 = now_ms();
	printf("BENCH malloc_loop_ms=%.3f\n", t1 - t0);
#if BENCH_HAVE_MI
	{
		void* probe = malloc(64);
		printf("BENCH mimalloc_version=%d\n", mi_version());
		printf("BENCH mimalloc_override=%d\n", (probe && mi_is_in_heap_region(probe)) ? 1 : 0);
		free(probe);
	}
#else
	printf("BENCH mimalloc_version=0\n");
	printf("BENCH mimalloc_override=0\n");
#endif
	printf("BENCH stringzilla_available=%d\n", findfiles_stringzilla_available());
}

int main(void) {
	RInitDesc desc;
	App app;
	Document* doc;
	char small_path[256], large_path[256];
	double t0, t1, startup_ms;
	int i;
	double samples[300];
	double sum = 0.0, p95;
	const char* use_sz_env;

	(void)use_sz_env;
	printf("BENCH backend=null\n");
	printf("BENCH machine=x86_64-linux\n");

	/* ---- 1. startup to editable (Rinit -> window + editor + small file + first frame) ---- */
	snprintf(small_path, sizeof(small_path), "/tmp/raven-editor-bench-small-%ld.txt", (long)getpid());
	snprintf(large_path, sizeof(large_path), "/tmp/raven-editor-bench-large-%ld.txt", (long)getpid());
	write_small_file(small_path);
	write_large_file(large_path);
	t0 = now_ms();
	memset(&desc, 0, sizeof(desc));
	desc.backend = R_BACKEND_NULL;
	desc.headless = R_TRUE;
	desc.worker_threads = 0;
	Rerror_set_callback(on_error);
	if (!Rinit_ex(&desc)) {
		fprintf(stderr, "cannot start Raven\n");
		return 1;
	}
	Rset_animations_enabled(R_FALSE);
	app_init(&app, 1);
	app_create_window(&app);
	doc = app_open_path(&app, small_path);
	if (!doc) {
		fprintf(stderr, "cannot open small file\n");
		return 1;
	}
	Rdraw_frame();
	startup_ms = now_ms() - t0;
	printf("BENCH startup_ms=%.3f\n", startup_ms);

	/* ---- 2. key to redraw p95 (300 samples, type a char + frame) ---- */
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	for (i = 0; i < 300; i++) {
		t0 = now_ms();
		Rwindow_inject_text(app.window, "a");
		Rwindow_request_redraw(app.window);
		Rdraw_frame();
		t1 = now_ms();
		samples[i] = t1 - t0;
		sum += samples[i];
	}
	qsort(samples, 300, sizeof(double), cmp_double);
	p95 = samples[284];
	printf("BENCH key_redraw_mean_ms=%.3f\n", sum / 300.0);
	printf("BENCH key_redraw_p95_ms=%.3f\n", p95);
	printf("BENCH key_redraw_max_ms=%.3f\n", samples[299]);

	/* ---- 3. 100MB file: open + first frame ---- */
	{
		Document* big;
		double open_ms, frame_ms;
		t0 = now_ms();
		big = app_open_path(&app, large_path);
		open_ms = now_ms() - t0;
		t0 = now_ms();
		Rdraw_frame();
		frame_ms = now_ms() - t0;
		printf("BENCH large_open_ms=%.3f\n", open_ms);
		printf("BENCH large_first_frame_ms=%.3f\n", frame_ms);
		if (big) {
			/* ---- 5a. Raven editor find over the 100MB text (not found: full scan) ---- */
			double find_ms;
			t0 = now_ms();
			bridge_set_search(&big->bridge, "ZZZ_NOT_FOUND_IN_FILE", 0);
			bridge_find_next(&big->bridge);
			find_ms = now_ms() - t0;
			printf("BENCH find_editor_100mb_ms=%.3f\n", find_ms);
			bridge_set_search(&big->bridge, "", 0);
		}
		/* keep the large file open in a tab for the column bench below */
	}

	/* ---- 4. 10k line column insert/delete/paste ---- */
	{
		char* text = (char*)malloc(10000 * 41 + 1);
		Document* coldoc;
		double t;
		int line, j;
		for (line = 0; line < 10000; line++) {
			for (j = 0; j < 40; j++) text[line * 41 + j] = (char)('0' + ((line + j) % 10));
			text[line * 41 + 40] = '\n';
		}
		text[10000 * 41] = '\0';
		coldoc = app_new_tab(&app, "col");
		bridge_set_text(&coldoc->bridge, text);
		free(text);
		bridge_set_cursor(&coldoc->bridge, (EdPos){ 0, 5 });
		app_column_extend_key(&app, 0, 0);
		app_column_extend_key(&app, 9999, 0);
		t0 = now_ms();
		app_column_insert_text(&app, "X");
		t = now_ms() - t0;
		printf("BENCH col_insert_10k_ms=%.3f\n", t);
		t0 = now_ms();
		app_column_delete(&app, 1);
		t = now_ms() - t0;
		printf("BENCH col_delete_10k_ms=%.3f\n", t);
		{
			char* clip = (char*)malloc(10000 * 4 + 1);
			size_t at = 0;
			for (i = 0; i < 10000; i++) {
				clip[at++] = 'A';
				clip[at++] = 'B';
				if (i + 1 < 10000) clip[at++] = '\n';
			}
			clip[at] = '\0';
			app_column_exit(&app);
			Rclipboard_set_text(clip);
			free(clip);
			bridge_set_cursor(&coldoc->bridge, (EdPos){ 0, 1 });
			app_column_extend_key(&app, 0, 0);
			app_column_extend_key(&app, 9999, 0);
			t0 = now_ms();
			app_column_paste(&app);
			t = now_ms() - t0;
			printf("BENCH col_paste_10k_ms=%.3f\n", t);
		}
		app_column_exit(&app);
	}

	/* ---- 5b. find in files pre-scan over the 100MB file (memmem vs StringZilla) ---- */
	{
		FileLoadOptions opts;
		LoadedFile lf;
		double t_mem, t_sz = 0.0;
		memset(&opts, 0, sizeof(opts));
		opts.mmap_threshold = FILELOAD_DEFAULT_MMAP_THRESHOLD;
		if (fileload_load(large_path, &opts, &lf)) {
			t0 = now_ms();
			findfiles_scan_buffer(lf.raw, lf.size, "ZZZ_NOT_FOUND_IN_FILE", 21, 0);
			t_mem = now_ms() - t0;
			printf("BENCH findfiles_memmem_100mb_ms=%.3f\n", t_mem);
#if BENCH_HAVE_MI
			(void)t_sz;
#endif
			if (findfiles_stringzilla_available()) {
				t0 = now_ms();
				findfiles_scan_buffer(lf.raw, lf.size, "ZZZ_NOT_FOUND_IN_FILE", 21, 1);
				t_sz = now_ms() - t0;
				printf("BENCH findfiles_stringzilla_100mb_ms=%.3f\n", t_sz);
			}
			fileload_unload(&lf);
		}
	}

	/* ---- 6. allocator loop ---- */
	bench_malloc_loop();

	app_shutdown(&app);
	Rshutdown();
	remove(small_path);
	remove(large_path);
	return 0;
}
