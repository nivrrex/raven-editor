/* App-level headless tests: tabs, files, save, goto line, EOL handling. */
#include "test_util.h"
#include "app.h"
#include "ui.h"

#include <unistd.h>

static void path_for(char* out, size_t cap, const char* name) {
	snprintf(out, cap, "/tmp/raven-editor-test-%ld-%s", (long)getpid(), name);
}

static void test_new_and_save(void) {
	App app;
	Document* doc;
	char path[256];
	size_t size = 0;
	char* content;

	path_for(path, sizeof(path), "save.txt");
	remove(path);
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);

	doc = app_new_tab(&app, "Untitled");
	CHECK(doc != NULL);
	CHECK_INT(app.doc_count, 1);
	CHECK_INT(doc->modified, 0);
	CHECK_STR(doc->path, "");
	CHECK_STR(Rtext_editor_get_text(doc->editor), "");

	bridge_insert(&doc->bridge, "hello\nworld");
	/* Raven's insert_text calls the changed callback, so the document is marked modified */
	CHECK_INT(doc->modified, 1);

	/* save to an explicit path (no dialog in headless) */
	CHECK_INT(app_save_document(&app, doc, 1, path), 1);
	CHECK_INT(doc->modified, 0);
	CHECK_STR(doc->path, path);

	content = Rfile_read(path, &size);
	CHECK(content != NULL);
	if (content) {
		CHECK_INT((int)size, 11);
		CHECK_STR(content, "hello\nworld");
		Rmemory_free(content);
	}

	/* reopen in a new tab */
	{
		Document* opened = app_open_path(&app, path);
		CHECK(opened != NULL);
		CHECK_INT(app.doc_count, 2);
		CHECK_INT(app.active, 1);
		CHECK_STR(Rtext_editor_get_text(opened->editor), "hello\nworld");
		CHECK_INT(opened->modified, 0);
		CHECK_STR(opened->language, "");
		CHECK_INT(opened->eol, EOL_LF);
		/* goto line clamps and moves the cursor */
		app_goto_line(&app, opened, 2);
		{
			EdPos pos = bridge_get_cursor(&opened->bridge);
			CHECK_INT(pos.line, 1);
			CHECK_INT(pos.col, 0);
		}
		app_goto_line(&app, opened, 999);
		{
			EdPos pos = bridge_get_cursor(&opened->bridge);
			CHECK_INT(pos.line, 1);
		}
		app_goto_line(&app, opened, 0);
		{
			EdPos pos = bridge_get_cursor(&opened->bridge);
			CHECK_INT(pos.line, 0);
		}
		/* close the opened tab; the first tab becomes active again */
		CHECK_INT(app_close_doc(&app, 1), 1);
		CHECK_INT(app.doc_count, 1);
		CHECK_INT(app.active, 0);
	}
	/* closing an inactive tab keeps the active document active */
	{
		Document* a = app_new_tab(&app, "a");
		Document* b = app_new_tab(&app, "b");
		Document* c = app_new_tab(&app, "c");
		CHECK(a && b && c);
		CHECK_INT(app.doc_count, 4);
		CHECK_INT(app.active, 3);
		/* active is c (index 3); close a (index 1) */
		CHECK_INT(app_close_doc(&app, 1), 1);
		CHECK_INT(app.doc_count, 3);
		CHECK_INT(app.active, 2);
		CHECK(app_active_doc(&app) == c);
		/* leave a single document for the next check */
		CHECK_INT(app_close_doc(&app, 0), 1);
		CHECK_INT(app_close_doc(&app, 0), 1);
		CHECK_INT(app.doc_count, 1);
		CHECK_INT(app.active, 0);
	}

	/* closing the last tab creates a fresh Untitled tab */
	CHECK_INT(app_close_doc(&app, 0), 1);
	CHECK_INT(app.doc_count, 1);
	CHECK_STR(Rtext_editor_get_text(app_active_doc(&app)->editor), "");

	app_shutdown(&app);
	remove(path);
}

static void test_crlf_roundtrip(void) {
	App app;
	Document* doc;
	char path[256];
	size_t size = 0;
	char* content;
	const char raw[] = "one\r\ntwo\r\nthree\r\n";

	path_for(path, sizeof(path), "crlf.txt");
	remove(path);
	CHECK(Rfile_write(path, raw, sizeof(raw) - 1));

	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = app_open_path(&app, path);
	CHECK(doc != NULL);
	CHECK_INT(doc->eol, EOL_CRLF);
	CHECK_STR(Rtext_editor_get_text(doc->editor), "one\ntwo\nthree\n");

	/* saving restores CRLF */
	bridge_insert(&doc->bridge, "four\n");
	CHECK_INT(app_save_document(&app, doc, 0, NULL), 1);
	content = Rfile_read(path, &size);
	CHECK(content != NULL);
	if (content) {
		CHECK_STR(content, "four\r\none\r\ntwo\r\nthree\r\n");
		CHECK_INT((int)size, 23);
		Rmemory_free(content);
	}

	/* mixed line endings are detected */
	{
		const char mixed[] = "a\r\nb\nc\r\n";
		path_for(path, sizeof(path), "mixed.txt");
		remove(path);
		CHECK(Rfile_write(path, mixed, sizeof(mixed) - 1));
		doc = app_open_path(&app, path);
		CHECK(doc != NULL);
		CHECK_INT(doc->eol, EOL_MIXED);
	}
	CHECK_INT(app_detect_eol("a\nb\n", 4), EOL_LF);
	CHECK_INT(app_detect_eol("a\r\nb\r\n", 6), EOL_CRLF);
	CHECK_INT(app_detect_eol("a\r\nb\n", 5), EOL_MIXED);
	CHECK_INT(app_detect_eol("", 0), EOL_LF);

	app_shutdown(&app);
	remove(path);
}

static void test_actions(void) {
	App app;
	Document* doc;
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = app_new_tab(&app, "Untitled");
	bridge_set_text(&doc->bridge, "line1\nline2");
	app_set_line_numbers(&app, 0);
	app_set_word_wrap(&app, 1);
	CHECK_INT(app.show_line_numbers, 0);
	CHECK_INT(app.word_wrap, 1);
	app_action(&app, "view.line_numbers");
	CHECK_INT(app.show_line_numbers, 1);
	app_action(&app, "view.eol");
	CHECK_INT(app.show_eol, 0);
	app_action(&app, "view.eol");
	CHECK_INT(app.show_eol, 1);
	app_action(&app, "file.new");
	CHECK_INT(app.doc_count, 2);
	app_action(&app, "view.next_tab");
	CHECK_INT(app.active, 0);
	app_action(&app, "view.prev_tab");
	CHECK_INT(app.active, 1);
	app_shutdown(&app);
}

static void test_tab_close_callback(void) {
	App app;
	Document *d0, *d1, *d2;
	Rid e0, e1, e2;
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	d0 = app_new_tab(&app, "a");
	d1 = app_new_tab(&app, "b");
	d2 = app_new_tab(&app, "c");
	CHECK(d0 && d1 && d2);
	e0 = d0->editor; e1 = d1->editor; e2 = d2->editor;
	CHECK_INT(app.doc_count, 3);
	CHECK_INT(app.active, 2);
	/* make a active, then close c (inactive, after the active one):
	 * the active document stays a (old code moved active to b) */
	app_action(&app, "view.next_tab");
	CHECK_INT(app.active, 0);
	CHECK_INT(app_on_tab_close(app.tab_view, 2, e2, &app), R_TRUE);
	CHECK_INT(app.doc_count, 2);
	CHECK_INT(app.active, 0);
	CHECK(app_active_doc(&app) == d0);
	Rwidget_destroy(e2);
	/* close a (inactive, before the active b): active shifts down and stays on b */
	app_action(&app, "view.next_tab");
	CHECK_INT(app.active, 1);
	CHECK_INT(app_on_tab_close(app.tab_view, 0, e0, &app), R_TRUE);
	CHECK_INT(app.doc_count, 1);
	CHECK_INT(app.active, 0);
	CHECK(app_active_doc(&app) == d1);
	Rwidget_destroy(e0);
	/* close the last tab: a fresh Untitled tab is opened on the next frame */
	CHECK_INT(app_on_tab_close(app.tab_view, 0, e1, &app), R_TRUE);
	CHECK_INT(app.doc_count, 0);
	CHECK_INT(app.active, -1);
	CHECK_INT(app.new_tab_pending, 1);
	Rwidget_destroy(e1);
	app_on_frame(0.0, &app);
	CHECK_INT(app.doc_count, 1);
	CHECK_INT(app.active, 0);
	CHECK(app_active_doc(&app) != NULL);
	CHECK_INT(app.new_tab_pending, 0);
	app_shutdown(&app);
}

static void test_drag_drop(void) {
	App app;
	char path[256];
	const char* paths[1];
	FILE* f;
	path_for(path, sizeof(path), "drop.txt");
	remove(path);
	f = fopen(path, "wb");
	CHECK(f != NULL);
	if (f) { fputs("dropped\n", f); fclose(f); }
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	app_new_tab(&app, "Untitled");
	Rdraw_frame();
	paths[0] = path;
	CHECK_INT(Rwindow_inject_drag(app.window, 200.0f, 200.0f, R_TRUE), R_TRUE);
	CHECK_INT(Rwindow_inject_drop(app.window, 200.0f, 200.0f, paths, 1, NULL), R_TRUE);
	CHECK_INT(app.doc_count, 2);
	CHECK_STR(Rtext_editor_get_text(app_active_doc(&app)->editor), "dropped\n");
	/* dropped text is inserted into the active document */
	CHECK_INT(Rwindow_inject_drag(app.window, 200.0f, 200.0f, R_TRUE), R_TRUE);
	CHECK_INT(Rwindow_inject_drop(app.window, 200.0f, 200.0f, NULL, 0, "XYZ"), R_TRUE);
	CHECK(strstr(Rtext_editor_get_text(app_active_doc(&app)->editor), "XYZ") != NULL);
	app_shutdown(&app);
	remove(path);
}

static void test_window_mode(void) {
	App app;
	Document* doc;
	char path[256];
	FILE* f;
	path_for(path, sizeof(path), "single-drop.txt");
	remove(path);
	f = fopen(path, "wb");
	CHECK(f != NULL);
	if (f) { fputs("single-drop\n", f); fclose(f); }
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	CHECK_INT(Rget_animations_enabled(), R_FALSE); /* caret/UI animations off: no per-frame repaint */
	CHECK_INT(app.window_mode, WINDOW_MODE_TABS);
	app_new_tab(&app, "a");
	app_new_tab(&app, "b");
	CHECK_INT(app.doc_count, 2);
	/* switching to single window closes unmodified extra tabs and reparents the active editor */
	CHECK_INT(app_set_window_mode(&app, WINDOW_MODE_SINGLE), 1);
	CHECK_INT(app.window_mode, WINDOW_MODE_SINGLE);
	CHECK_INT(app.doc_count, 1);
	CHECK_INT(app.active, 0);
	CHECK(app.tab_view == R_INVALID_ID);
	CHECK(Rwidget_is_valid(app.single_host));
	CHECK(Rwidget_get_parent(app_active_doc(&app)->editor) == app.single_host);
	Rdraw_frame();
	{
		float ex = 0.0f, ey = 0.0f, ew = 0.0f, eh = 0.0f;
		Rwidget_get_rect(app_active_doc(&app)->editor, &ex, &ey, &ew, &eh);
		CHECK(ew > 800.0f);
		CHECK(eh > 400.0f); /* regression: editor must fill the single-window area */
	}
	/* file.new replaces the single document */
	app_action(&app, "file.new");
	CHECK_INT(app.doc_count, 1);
	CHECK_STR(Rtext_editor_get_text(app_active_doc(&app)->editor), "");
	/* opening a path replaces the single document */
	CHECK(app_open_path(&app, path) != NULL);
	CHECK_INT(app.doc_count, 1);
	CHECK_STR(Rtext_editor_get_text(app_active_doc(&app)->editor), "single-drop\n");
	CHECK(Rwidget_get_parent(app_active_doc(&app)->editor) == app.single_host);
	/* switching back to tabs keeps the current document in the tab view */
	CHECK_INT(app_set_window_mode(&app, WINDOW_MODE_TABS), 1);
	CHECK_INT(app.window_mode, WINDOW_MODE_TABS);
	CHECK_INT(app.doc_count, 1);
	CHECK(Rwidget_is_valid(app.tab_view));
	CHECK_INT(Rtab_view_get_tab_count(app.tab_view), 1);
	CHECK(Rwidget_get_parent(app_active_doc(&app)->editor) == app.tab_view);
	Rdraw_frame();
	/* a modified non-active tab blocks switching to single-window mode */
	app_new_tab(&app, "second");
	CHECK_INT(app.doc_count, 2);
	app.docs[0]->modified = 1;
	CHECK_INT(app_set_window_mode(&app, WINDOW_MODE_SINGLE), 0);
	CHECK_INT(app.window_mode, WINDOW_MODE_TABS);
	CHECK_INT(app.doc_count, 2);
	app_shutdown(&app);
	remove(path);
}

static void test_settings_row_alignment(void) {
	App app;
	Rid label, row;
	float lx = 0.0f, ly = 0.0f, lw = 0.0f, lh = 0.0f;
	float rx = 0.0f, ry = 0.0f, rw = 0.0f, rh = 0.0f;
	CHECK(app_init(&app, 0));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	ui_open_settings_dialog(&app);
	CHECK(app.settings_dialog != R_INVALID_ID);
	Rdraw_frame();
	label = Rwidget_find(app.settings_dialog, "settings.label");
	CHECK(label != R_INVALID_ID);
	if (label != R_INVALID_ID) {
		row = Rwidget_get_parent(label);
		CHECK(row != R_INVALID_ID);
		Rwidget_get_rect(label, &lx, &ly, &lw, &lh);
		Rwidget_get_rect(row, &rx, &ry, &rw, &rh);
		(void)lx; (void)lw; (void)rx; (void)rw;
		CHECK((ly + lh * 0.5f) > (ry + rh * 0.5f) - 1.5f);
		CHECK((ly + lh * 0.5f) < (ry + rh * 0.5f) + 1.5f);
	}
	if (app.settings_dialog != R_INVALID_ID) Rdialog_close(app.settings_dialog, 0);
	app_shutdown(&app);
}

static void test_context_menu(void) {
	App app;
	Document* doc;
	Rid editor, item;
	float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
	CHECK(app_init(&app, 1));
	app.settings.theme = 1; /* force light */
	CHECK(app_create_window(&app) != R_INVALID_ID);
	/* the editor input color is pure white, brighter than its border */
	Rtheme_get_color(R_COLOR_INPUT, &r, &g, &b, &a);
	CHECK(r > 0.99f && g > 0.99f && b > 0.99f && a > 0.99f);
	doc = app_new_tab(&app, NULL);
	CHECK(doc != NULL);
	if (!doc) { app_shutdown(&app); return; }
	editor = doc->editor;
	Rdraw_frame();
	/* right click opens the editor context menu */
	CHECK_INT(Rtest_right_click(editor), R_TRUE);
	Rdraw_frame();
	CHECK_INT(Rwindow_get_popup_count(app.window) > 0, 1);
	item = Rtest_find(app.window, "context.undo");
	CHECK(item != R_INVALID_ID);
	Rwindow_close_popups(app.window);
	Rdraw_frame();
	/* a context menu item runs its action */
	bridge_insert(&doc->bridge, "abc");
	Rdraw_frame();
	CHECK_STR(Rtext_editor_get_text(editor), "abc");
	CHECK_INT(Rtest_right_click(editor), R_TRUE);
	Rdraw_frame();
	item = Rtest_find(app.window, "context.undo");
	CHECK(item != R_INVALID_ID);
	if (item != R_INVALID_ID) {
		CHECK_INT(Rtest_click(item), R_TRUE);
		Rdraw_frame();
	}
	CHECK_STR(Rtext_editor_get_text(editor), "");
	app_shutdown(&app);
}

static void test_window_size(void) {
	App app;
	int w = 0, h = 0;
	char dir[256], path[256], buf[2048];
	FILE* f;
	size_t n;
	CHECK(app_init(&app, 0));
	app.settings.window_width = 900;
	app.settings.window_height = 600;
	app.settings.remember_window_size = 1;
	CHECK(app_create_window(&app) != R_INVALID_ID);
	Rwindow_get_size(app.window, &w, &h);
	CHECK_INT(w, 900);
	CHECK_INT(h, 600);
	/* changing the setting resizes the window immediately */
	app.settings.window_width = 1100;
	app.settings.window_height = 720;
	app_apply_settings(&app);
	Rwindow_get_size(app.window, &w, &h);
	CHECK_INT(w, 1100);
	CHECK_INT(h, 720);
	/* resize callback remembers the size only when enabled */
	app_on_window_resize(app.window, 1024, 768, &app);
	CHECK_INT(app.settings.window_width, 1024);
	CHECK_INT(app.settings.window_height, 768);
	app.settings.remember_window_size = 0;
	app_on_window_resize(app.window, 800, 500, &app);
	CHECK_INT(app.settings.window_width, 1024);
	CHECK_INT(app.settings.window_height, 768);
	CHECK_INT(app_save_window_size(&app), 0);
	/* saving with remember on writes the actual window size */
	app.settings.remember_window_size = 1;
	Rwindow_set_size(app.window, 1000, 660);
	Rwindow_get_size(app.window, &w, &h);
	CHECK_INT(w, 1000);
	CHECK_INT(h, 660);
	snprintf(dir, sizeof(dir), "/tmp/raven-editor-winsize-%ld", (long)getpid());
	mkdir(dir, 0700);
	setenv("XDG_CONFIG_HOME", dir, 1);
	CHECK_INT(app_save_window_size(&app), 1);
	CHECK_INT(app.settings.window_width, 1000);
	CHECK_INT(app.settings.window_height, 660);
	snprintf(path, sizeof(path), "%s/raven-editor/config.ini", dir);
	f = fopen(path, "rb");
	CHECK(f != NULL);
	if (f) {
		n = fread(buf, 1, sizeof(buf) - 1, f);
		buf[n] = '\0';
		fclose(f);
		CHECK(strstr(buf, "window_width=1000\n") != NULL);
		CHECK(strstr(buf, "window_height=660\n") != NULL);
	}
	unsetenv("XDG_CONFIG_HOME");
	remove(path);
	snprintf(buf, sizeof(buf), "%s/raven-editor", dir);
	rmdir(buf);
	rmdir(dir);
	app_shutdown(&app);
}

static void test_arena_editing(void) {
	App app;
	Document* doc;
	char path[256];
	FILE* f;
	path_for(path, sizeof(path), "arena.txt");
	remove(path);
	f = fopen(path, "wb");
	CHECK(f != NULL);
	if (f) {
		int i;
		for (i = 0; i < 500; i++) fprintf(f, "line-%03d: alpha beta gamma delta epsilon\n", i);
		fclose(f);
	}
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = app_open_path(&app, path);
	CHECK(doc != NULL);
	if (doc) {
		CHECK(strstr(Rtext_editor_get_text(doc->editor), "line-499:") != NULL);
		/* editing a line backed by the bulk arena detaches it safely */
		bridge_set_cursor(&doc->bridge, (EdPos){ 0, 0 });
		bridge_insert(&doc->bridge, "X");
		CHECK(strncmp(Rtext_editor_get_text(doc->editor), "Xline-000:", 10) == 0);
		bridge_undo(&doc->bridge);
		CHECK(strncmp(Rtext_editor_get_text(doc->editor), "line-000:", 9) == 0);
		/* CRLF input still normalizes through the fallback path */
		bridge_set_text(&doc->bridge, "a\r\nb\r\n");
		CHECK_STR(Rtext_editor_get_text(doc->editor), "a\nb\n");
	}
	app_shutdown(&app);
	remove(path);
}

int main(void) {
	if (!test_init_raven()) {
		fprintf(stderr, "cannot start Raven headless\n");
		return 1;
	}
	test_new_and_save();
	test_crlf_roundtrip();
	test_actions();
	test_tab_close_callback();
	test_drag_drop();
	test_window_mode();
	test_settings_row_alignment();
	test_context_menu();
	test_window_size();
	test_arena_editing();
	Rshutdown();
	return test_report("test_smoke");
}
