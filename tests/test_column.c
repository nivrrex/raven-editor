/* Column mode tests: colmodel pure ops + app-level column operations (headless). */
#include "test_util.h"
#include "app.h"
#include "colmodel.h"

#include <time.h>
#include <unistd.h>

static double now_ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

/* ---------------------------------------------------------------------------
 *  Pure model and rectangle operations
 * ------------------------------------------------------------------------- */

static void test_selection_model(void) {
	ColumnSelection sel;
	int fl, ll, lc, rc;
	colsel_init(&sel);
	CHECK_INT(colsel_is_active(&sel), 0);
	colsel_begin(&sel, 3, 5);
	CHECK_INT(colsel_is_active(&sel), 1);
	colsel_set_caret(&sel, 7, 2);
	colsel_bounds(&sel, &fl, &ll, &lc, &rc);
	CHECK_INT(fl, 3); CHECK_INT(ll, 7); CHECK_INT(lc, 2); CHECK_INT(rc, 5);
	colsel_extend(&sel, -10, -10, 5); /* clamps to line 0, col 0 */
	CHECK_INT(sel.caret.line, 0);
	CHECK_INT(sel.caret.visual_col, 0);
	colsel_extend(&sel, 10, 0, 5);
	CHECK_INT(sel.caret.line, 4);
	colsel_clear(&sel);
	CHECK_INT(colsel_is_active(&sel), 0);
}

static void test_colmodel(void) {
	const char* lines3[] = { "abcdef", "ab", "abcdefgh" };
	const char* empty[] = { "abc", "", "xyz" };
	const char* tabs[] = { "\tabc", "a\tb", "\t" };
	const char* utf8[] = { "h\xC3\xA9llo", "\xE4\xB8\xADx" };
	ColEditResult res;
	char* text;
	size_t len = 0;
	int rows = 0;

	/* copy rectangle [1,4) clipped to each line */
	text = colmodel_copy(lines3, 3, 1, 4, 4, &len, &rows);
	CHECK_STR(text, "bcd\nb\nbcd");
	CHECK_INT(rows, 3);
	CHECK_INT((int)len, 9);
	free(text);

	/* insert at column 2 with pad_short off: short line "ab" is at the column, no padding */
	CHECK_INT(colmodel_replace(lines3, 3, 2, 2, "XY", 4, 0, &res), 1);
	CHECK_STR(res.text, "abXYcdef\nabXY\nabXYcdefgh");
	coledit_result_free(&res);

	/* short line with pad_short on */
	{
		const char* shorty[] = { "a", "", "abc" };
		CHECK_INT(colmodel_replace(shorty, 3, 2, 2, "Q", 4, 1, &res), 1);
		CHECK_STR(res.text, "a Q\n  Q\nabQc");
		coledit_result_free(&res);
		CHECK_INT(colmodel_replace(shorty, 3, 2, 2, "Q", 4, 0, &res), 1);
		CHECK_STR(res.text, "aQ\nQ\nabQc");
		coledit_result_free(&res);
	}

	/* replace rectangle [1,3) with "X" */
	{
		const char* rect[] = { "abcdef", "ab", "a" };
		CHECK_INT(colmodel_replace(rect, 3, 1, 3, "X", 4, 0, &res), 1);
		CHECK_STR(res.text, "aXdef\naX\naX");
		coledit_result_free(&res);
	}

	/* empty line in the middle */
	CHECK_INT(colmodel_replace(empty, 3, 1, 1, "X", 4, 1, &res), 1);
	CHECK_STR(res.text, "aXbc\n X\nxXyz");
	coledit_result_free(&res);

	/* delete rectangle [1,3): short lines clipped, lines shorter than left unchanged */
	CHECK_INT(colmodel_delete(lines3, 3, 1, 3, 4, &res), 1);
	CHECK_STR(res.text, "adef\na\nadefgh");
	coledit_result_free(&res);
	CHECK_INT(colmodel_delete(empty, 3, 1, 2, 4, &res), 1);
	CHECK_STR(res.text, "ac\n\nxz");
	coledit_result_free(&res);
	/* deleting past the end of a line removes the rest of it */
	{
		const char* eol[] = { "abc", "ab" };
		CHECK_INT(colmodel_delete(eol, 2, 1, 99, 4, &res), 1);
		CHECK_STR(res.text, "a\na");
		coledit_result_free(&res);
	}

	/* tabs: tab width 4: "\tabc" has visual width 7 */
	CHECK_INT(col_line_width("\tabc", 4), 7);
	CHECK_INT(col_line_offset("\tabc", 4, 4), 1);
	CHECK_INT(col_line_offset("\tabc", 0, 4), 0);
	CHECK_INT(col_line_offset("a\tb", 4, 4), 2);
	CHECK_INT(col_line_width("a\tb", 4), 5);
	text = colmodel_copy(tabs, 3, 0, 4, 4, &len, &rows);
	CHECK_STR(text, "\t\na\t\n\t");
	CHECK_INT(rows, 3);
	free(text);
	CHECK_INT(colmodel_delete(tabs, 3, 1, 4, 4, &res), 1);
	/* "\tabc": col 1..4 spans the tab -> tab removed; "a\tb": col 1..4 removes tab; "\t": unchanged (width 4 > left 1 -> tab removed) */
	CHECK_STR(res.text, "abc\nab\n");
	coledit_result_free(&res);

	/* UTF-8: code points count as one visual column */
	CHECK_INT(col_line_width(utf8[0], 4), 5);
	CHECK_INT(col_line_width(utf8[1], 4), 2);
	text = colmodel_copy(utf8, 2, 1, 3, 4, &len, &rows);
	CHECK_STR(text, "\xC3\xA9l\nx");
	free(text);
	CHECK_INT(colmodel_replace(utf8, 2, 1, 2, "E", 4, 0, &res), 1);
	CHECK_STR(res.text, "hEllo\n\xE4\xB8\xAD" "E");
	coledit_result_free(&res);

	/* paste rectangle: rows on matching lines ("XY", "", "Z") */
	{
		const char* base[] = { "abc", "def", "ghi" };
		CHECK_INT(colmodel_paste(base, 3, 1, "XY\n\nZ", 6, 4, 1, &res), 1);
		CHECK_STR(res.text, "aXYbc\ndef\ngZhi");
		coledit_result_free(&res);
	}
	/* paste with padding on short lines */
	{
		const char* shorty[] = { "a", "", "xyz" };
		CHECK_INT(colmodel_paste(shorty, 3, 2, "11\n22\n33", 8, 4, 1, &res), 1);
		CHECK_STR(res.text, "a 11\n  22\nxy33z");
		coledit_result_free(&res);
		CHECK_INT(colmodel_paste(shorty, 3, 2, "11\n22\n33", 8, 4, 0, &res), 1);
		CHECK_STR(res.text, "a11\n22\nxy33z");
		coledit_result_free(&res);
	}
	/* paste more rows than lines: new lines appended (padded when pad_short) */
	{
		const char* one[] = { "abc" };
		CHECK_INT(colmodel_paste(one, 1, 1, "X\nY\nZ", 5, 4, 1, &res), 1);
		CHECK_STR(res.text, "aXbc\n Y\n Z");
		CHECK_INT(res.line_count, 3);
		coledit_result_free(&res);
		CHECK_INT(colmodel_paste(one, 1, 1, "X\nY", 3, 4, 0, &res), 1);
		CHECK_STR(res.text, "aXbc\nY");
		coledit_result_free(&res);
	}
	/* line offsets for visual layer */
	{
		int* froms = NULL;
		int* tos = NULL;
		int n = colmodel_line_offsets(lines3, 3, 0, 2, 1, 3, 4, &froms, &tos);
		CHECK_INT(n, 3);
		if (n == 3) {
			CHECK_INT(froms[0], 1); CHECK_INT(tos[0], 3);
			CHECK_INT(froms[1], 1); CHECK_INT(tos[1], 2);
			CHECK_INT(froms[2], 1); CHECK_INT(tos[2], 3);
		}
		free(froms);
		free(tos);
	}
}

/* ---------------------------------------------------------------------------
 *  App-level column operations
 * ------------------------------------------------------------------------- */

static const char* doc_text(App* app) {
	Document* doc = app_active_doc(app);
	return doc ? Rtext_editor_get_text(doc->editor) : "";
}

static Document* new_doc(App* app, const char* text) {
	Document* doc = app_new_tab(app, "col");
	bridge_set_text(&doc->bridge, text);
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 0 });
	return doc;
}

static void test_app_column_insert_delete(void) {
	App app;
	Document* doc;

	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = new_doc(&app, "abcdef\nab\nabcdefgh");

	/* begin at (0,1), extend down 2 lines and right 2 columns */
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	app_column_extend_key(&app, 0, 0);
	CHECK_INT(app_column_active(&app), 1);
	app_column_extend_key(&app, 2, 0);
	app_column_extend_key(&app, 0, 2);
	CHECK_INT(app.column.anchor.line, 0);
	CHECK_INT(app.column.anchor.visual_col, 1);
	CHECK_INT(app.column.caret.line, 2);
	CHECK_INT(app.column.caret.visual_col, 3);
	/* visual layer: 3 native selections (short line 2 is clipped to its end) */
	CHECK_INT(bridge_cursor_count(&doc->bridge), 3);

	/* typing replaces the rectangle on every line, one undo step */
	app_column_insert_text(&app, "X");
	CHECK_STR(doc_text(&app), "aXdef\naX\naXdefgh");
	CHECK_INT(app.column.anchor.visual_col, 2);
	CHECK_INT(app.column.caret.visual_col, 2);
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "abcdef\nab\nabcdefgh");
	bridge_redo(&doc->bridge);
	CHECK_STR(doc_text(&app), "aXdef\naX\naXdefgh");

	/* zero-width insert with pad_short on and off (line 1 is empty, shorter than column 2) */
	bridge_set_text(&doc->bridge, "abc\n\nxyz");
	app_column_exit(&app);
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 2 });
	app.column_pad_short = 1;
	app_column_extend_key(&app, 0, 0);
	app_column_extend_key(&app, 2, 0);
	app_column_insert_text(&app, "Q");
	CHECK_STR(doc_text(&app), "abQc\n  Q\nxyQz");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "abc\n\nxyz");
	app_column_exit(&app);
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 2 });
	app.column_pad_short = 0;
	app_column_extend_key(&app, 0, 0);
	app_column_extend_key(&app, 2, 0);
	app_column_insert_text(&app, "Q");
	CHECK_STR(doc_text(&app), "abQc\nQ\nxyQz");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "abc\n\nxyz");
	app.column_pad_short = 1;

	/* delete rectangle */
	bridge_set_text(&doc->bridge, "abcdef\nab\nabcdefgh");
	app_column_exit(&app);
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	app_column_extend_key(&app, 0, 0);
	app_column_extend_key(&app, 2, 0);
	app_column_extend_key(&app, 0, 2);
	app_column_delete(&app, 0);
	CHECK_STR(doc_text(&app), "adef\na\nadefgh");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "abcdef\nab\nabcdefgh");

	/* backspace at zero-width caret deletes one column to the left on each line */
	bridge_set_text(&doc->bridge, "abc\ndef\nghi");
	app_column_exit(&app);
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 2 });
	app_column_extend_key(&app, 0, 0);
	app_column_extend_key(&app, 2, 0);
	app_column_delete(&app, 1);
	CHECK_STR(doc_text(&app), "ac\ndf\ngi");
	CHECK_INT(app.column.anchor.visual_col, 1);
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "abc\ndef\nghi");
	/* Delete key at zero-width caret deletes one column to the right */
	app_column_delete(&app, 0);
	CHECK_STR(doc_text(&app), "ac\ndf\ngi");

	/* tabs: column math with tab_width 4 */
	bridge_set_text(&doc->bridge, "\tabc\na\tb");
	app_column_exit(&app);
	app.tab_width = 4;
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 0 });
	app_column_extend_key(&app, 0, 0);
	app_column_extend_key(&app, 1, 0);
	app_column_extend_key(&app, 0, 4); /* rectangle [0,4): first tab of line 0, "a\tb" col 0..4 = "a\t" */
	app_column_delete(&app, 0);
	CHECK_STR(doc_text(&app), "abc\nb");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "\tabc\na\tb");

	/* UTF-8: é is 2 bytes but one column */
	bridge_set_text(&doc->bridge, "h\xC3\xA9llo\n\xE4\xB8\xADx");
	app_column_exit(&app);
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	app_column_extend_key(&app, 0, 0);
	app_column_extend_key(&app, 1, 0);
	app_column_extend_key(&app, 0, 2); /* cols [1,3): "él" and "中x" */
	app_column_delete(&app, 0);
	CHECK_STR(doc_text(&app), "hlo\n\xE4\xB8\xAD");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "h\xC3\xA9llo\n\xE4\xB8\xADx");
	/* insert at col 1 on both lines (zero-width column) */
	app_column_exit(&app);
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	app_column_extend_key(&app, 0, 0);
	app_column_extend_key(&app, 1, 0);
	app_column_insert_text(&app, "Z");
	CHECK_STR(doc_text(&app), "hZ\xC3\xA9llo\n\xE4\xB8\xAD" "Zx");

	/* Esc exits column mode (injected key path) */
	app_column_exit(&app);
	bridge_set_text(&doc->bridge, "abc\ndef");
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 0 });
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	CHECK_INT(app_column_active(&app), 1);
	CHECK_INT(bridge_cursor_count(&doc->bridge), 2);
	Rwindow_inject_key(app.window, R_KEY_RIGHT, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_RIGHT, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	CHECK_INT(app.column.caret.visual_col, 1);
	Rwindow_inject_key(app.window, R_KEY_ESCAPE, R_TRUE, 0);
	Rwindow_inject_key(app.window, R_KEY_ESCAPE, R_FALSE, 0);
	CHECK_INT(app_column_active(&app), 0);
	CHECK_INT(bridge_cursor_count(&doc->bridge), 1);

	/* text events in column mode go through the column insert path */
	app_column_exit(&app);
	bridge_set_text(&doc->bridge, "abc\ndef");
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_text(app.window, "Z");
	CHECK_STR(doc_text(&app), "aZbc\ndZef");
	/* undo exits column mode and restores in one step */
	Rwindow_inject_key(app.window, R_KEY_Z, R_TRUE, R_MOD_CTRL);
	Rwindow_inject_key(app.window, R_KEY_Z, R_FALSE, R_MOD_CTRL);
	CHECK_INT(app_column_active(&app), 0);
	CHECK_STR(doc_text(&app), "abc\ndef");

	/* sync from native multi-selections (the Alt+left drag path) */
	app_column_exit(&app);
	bridge_set_text(&doc->bridge, "abcdef\nab\nabcdefgh");
	{
		BridgeLineSel sels[3];
		sels[0].anchor = (EdPos){ 0, 1 }; sels[0].caret = (EdPos){ 0, 3 };
		sels[1].anchor = (EdPos){ 1, 1 }; sels[1].caret = (EdPos){ 1, 2 };
		sels[2].anchor = (EdPos){ 2, 1 }; sels[2].caret = (EdPos){ 2, 3 };
		CHECK_INT(bridge_set_line_selections(&doc->bridge, sels, 3, 0), 1);
		app_column_sync_from_editor(&app, doc);
		CHECK_INT(app_column_active(&app), 1);
		CHECK_INT(app.column.anchor.line, 0);
		CHECK_INT(app.column.anchor.visual_col, 1);
		CHECK_INT(app.column.caret.line, 2);
		CHECK_INT(app.column.caret.visual_col, 3);
	}

	app_shutdown(&app);
}

static void test_app_column_clipboard(void) {
	App app;
	Document* doc;
	const char* clip;

	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = new_doc(&app, "abcd\nefgh\nijkl");

	/* copy rectangle [1,3) on lines 0..2 -> "bc\nfg\njk" */
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	app_column_extend_key(&app, 0, 0);
	app_column_extend_key(&app, 2, 0);
	app_column_extend_key(&app, 0, 2);
	CHECK_INT(app_column_copy(&app, 0), 1);
	clip = Rclipboard_get_text();
	CHECK_STR(clip, "bc\nfg\njk");

	/* paste at column 0 of line 0 */
	app_column_exit(&app);
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 0 });
	app_column_extend_key(&app, 0, 0);
	CHECK_INT(app_column_paste(&app), 1);
	CHECK_STR(doc_text(&app), "bcabcd\nfgefgh\njkijkl");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "abcd\nefgh\nijkl");

	/* cut rectangle [1,3): clipboard updated, text loses the block, one undo */
	app_column_exit(&app);
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	app_column_extend_key(&app, 0, 0);
	app_column_extend_key(&app, 2, 0);
	app_column_extend_key(&app, 0, 2);
	CHECK_INT(app_column_copy(&app, 1), 1);
	CHECK_STR(Rclipboard_get_text(), "bc\nfg\njk");
	CHECK_STR(doc_text(&app), "ad\neh\nil");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "abcd\nefgh\nijkl");

	/* paste with short lines, pad_short on and off */
	app_column_exit(&app);
	bridge_set_text(&doc->bridge, "abcd\na\nxyz");
	Rclipboard_set_text("11\n22\n33");
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 2 });
	app.column_pad_short = 1;
	app_column_extend_key(&app, 0, 0);
	app_column_extend_key(&app, 2, 0);
	CHECK_INT(app_column_paste(&app), 1);
	CHECK_STR(doc_text(&app), "ab11cd\na 22\nxy33z");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "abcd\na\nxyz");
	app.column_pad_short = 0;
	app_column_paste(&app);
	CHECK_STR(doc_text(&app), "ab11cd\na22\nxy33z");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "abcd\na\nxyz");
	app.column_pad_short = 1;

	/* paste beyond the last line appends new lines */
	app_column_exit(&app);
	bridge_set_text(&doc->bridge, "abc");
	Rclipboard_set_text("X\nY\nZ");
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	app_column_extend_key(&app, 0, 0);
	CHECK_INT(app_column_paste(&app), 1);
	CHECK_STR(doc_text(&app), "aXbc\n Y\n Z");

	/* Ctrl+C / Ctrl+V through injected keys in column mode */
	app_column_exit(&app);
	bridge_set_text(&doc->bridge, "abcd\nefgh");
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_RIGHT, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_RIGHT, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_RIGHT, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_RIGHT, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_C, R_TRUE, R_MOD_CTRL);
	Rwindow_inject_key(app.window, R_KEY_C, R_FALSE, R_MOD_CTRL);
	CHECK_STR(Rclipboard_get_text(), "bc\nfg");
	app_column_exit(&app);
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 0 });
	app_column_extend_key(&app, 0, 0);
	Rwindow_inject_key(app.window, R_KEY_V, R_TRUE, R_MOD_CTRL);
	Rwindow_inject_key(app.window, R_KEY_V, R_FALSE, R_MOD_CTRL);
	CHECK_STR(doc_text(&app), "bcabcd\nfgefgh");

	app_shutdown(&app);
}

static void test_crlf_column(void) {
	App app;
	Document* doc;
	char path[256];
	size_t size = 0;
	char* content;
	FILE* f;
	const char raw[] = "abc\r\ndef\r\nghi\r\n";

	snprintf(path, sizeof(path), "/tmp/raven-editor-col-%ld.txt", (long)getpid());
	remove(path);
	f = fopen(path, "wb");
	CHECK(f != NULL);
	if (f) { fwrite(raw, 1, sizeof(raw) - 1, f); fclose(f); }

	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = app_open_path(&app, path);
	CHECK(doc != NULL);
	CHECK_INT(doc->eol, EOL_CRLF);
	CHECK_STR(doc_text(&app), "abc\ndef\nghi\n");

	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	app_column_extend_key(&app, 0, 0);
	app_column_extend_key(&app, 2, 0);
	app_column_insert_text(&app, "X");
	CHECK_STR(doc_text(&app), "aXbc\ndXef\ngXhi\n");
	CHECK_INT(app_save_document(&app, doc, 0, NULL), 1);
	content = Rfile_read(path, &size);
	CHECK(content != NULL);
	if (content) {
		CHECK_STR(content, "aXbc\r\ndXef\r\ngXhi\r\n");
		Rmemory_free(content);
	}
	app_shutdown(&app);
	remove(path);
}

static void test_column_perf_10k(void) {
	App app;
	Document* doc;
	size_t line_len = 40;
	size_t total = 10000 * (line_len + 1);
	char* text = (char*)malloc(total + 1);
	int i, j;
	double t0, t1;
	size_t len = 0;

	for (i = 0; i < 10000; i++) {
		for (j = 0; j < (int)line_len; j++) text[i * (line_len + 1) + j] = (char)('0' + ((i + j) % 10));
		text[i * (line_len + 1) + line_len] = '\n';
	}
	text[total] = '\0';
	(void)len;
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = app_new_tab(&app, "10k");
	bridge_set_text(&doc->bridge, text);
	free(text);
	CHECK_INT(bridge_line_count(&doc->bridge), 10001);

	/* select rectangle lines 0..9999, columns [5,5) then insert */
	t0 = now_ms();
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 5 });
	app_column_extend_key(&app, 0, 0);
	app_column_extend_key(&app, 9999, 0);
	t1 = now_ms();
	printf("column select 10k lines (visual sync): %.2f ms\n", t1 - t0);

	t0 = now_ms();
	app_column_insert_text(&app, "X");
	t1 = now_ms();
	printf("column insert 10k lines: %.2f ms\n", t1 - t0);
	CHECK_INT(bridge_line_length(&doc->bridge, 0), 41);
	CHECK_INT(bridge_line_length(&doc->bridge, 9999), 41);

	t0 = now_ms();
	app_column_delete(&app, 1); /* backspace at col 6 -> delete col 5..6 */
	t1 = now_ms();
	printf("column delete 10k lines: %.2f ms\n", t1 - t0);
	CHECK_INT(bridge_line_length(&doc->bridge, 0), 40);

	/* rectangle delete [2,6) */
	app_column_exit(&app);
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 2 });
	app_column_extend_key(&app, 0, 0);
	app_column_extend_key(&app, 9999, 0);
	app_column_extend_key(&app, 0, 4);
	t0 = now_ms();
	app_column_delete(&app, 0);
	t1 = now_ms();
	printf("column range delete [2,6) 10k lines: %.2f ms\n", t1 - t0);
	CHECK_INT(bridge_line_length(&doc->bridge, 0), 36);

	/* paste a 10k-row rectangle at col 1 */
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
		bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
		app_column_extend_key(&app, 0, 0);
		app_column_extend_key(&app, 9999, 0);
		t0 = now_ms();
		app_column_paste(&app);
		t1 = now_ms();
		printf("column paste 10k rows: %.2f ms\n", t1 - t0);
		CHECK_INT(bridge_line_length(&doc->bridge, 0), 38);
		CHECK_INT(bridge_line_length(&doc->bridge, 9999), 38);
	}

	/* one undo restores the 10k paste */
	app_column_exit(&app);
	bridge_undo(&doc->bridge);
	CHECK_INT(bridge_line_length(&doc->bridge, 0), 36);

	app_shutdown(&app);
}

static void test_column_exit_keys(void) {
	App app;
	Document* doc;
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = app_new_tab(&app, "colkeys");
	bridge_set_text(&doc->bridge, "abc\ndef\nghi");
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	CHECK_INT(app_column_active(&app), 1);
	/* PageDown leaves column mode instead of moving native cursors behind the model */
	Rwindow_inject_key(app.window, R_KEY_PAGE_DOWN, R_TRUE, 0);
	Rwindow_inject_key(app.window, R_KEY_PAGE_DOWN, R_FALSE, 0);
	CHECK_INT(app_column_active(&app), 0);
	/* Tab also leaves column mode */
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	CHECK_INT(app_column_active(&app), 1);
	Rwindow_inject_key(app.window, R_KEY_TAB, R_TRUE, 0);
	Rwindow_inject_key(app.window, R_KEY_TAB, R_FALSE, 0);
	CHECK_INT(app_column_active(&app), 0);
	app_shutdown(&app);
}

static void test_column_interactions(void) {
	App app;
	Document* doc;
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = app_new_tab(&app, "coli");
	bridge_set_text(&doc->bridge, "abc\ndef\nghi");
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	/* Ctrl+F in column mode leaves column mode and opens the find bar */
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	CHECK_INT(app_column_active(&app), 1);
	Rwindow_inject_key(app.window, R_KEY_F, R_TRUE, R_MOD_CTRL);
	Rwindow_inject_key(app.window, R_KEY_F, R_FALSE, R_MOD_CTRL);
	CHECK_INT(app_column_active(&app), 0);
	CHECK_INT(Rtext_editor_is_find_shown(doc->editor), 1);
	/* typing in the find bar must not be applied as a column edit */
	Rwindow_inject_text(app.window, "xyz");
	CHECK_STR(Rtext_editor_get_text(doc->editor), "abc\ndef\nghi");
	bridge_hide_find(&doc->bridge);
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	/* Ctrl+Alt+Down (native add-cursor-row) leaves column mode */
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	CHECK_INT(app_column_active(&app), 1);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_TRUE, R_MOD_CTRL | R_MOD_ALT);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_FALSE, R_MOD_CTRL | R_MOD_ALT);
	CHECK_INT(app_column_active(&app), 0);
	/* new tab, goto line, menu undo and a plain Enter leave column mode */
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	CHECK_INT(app_column_active(&app), 1);
	app_new_tab(&app, "other");
	CHECK_INT(app_column_active(&app), 0);
	app_close_doc(&app, app.active);
	doc = app_active_doc(&app);
	bridge_set_text(&doc->bridge, "abc\ndef");
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	app_goto_line(&app, doc, 2);
	CHECK_INT(app_column_active(&app), 0);
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	app_action(&app, "edit.undo");
	CHECK_INT(app_column_active(&app), 0);
	/* line actions invoked from the menu (app_action) also leave column mode */
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 1 });
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	CHECK_INT(app_column_active(&app), 1);
	app_action(&app, "line.delete");
	CHECK_INT(app_column_active(&app), 0);
	/* Enter with auto indent off in column mode inserts a plain newline */
	app.settings.auto_indent = 0;
	app_apply_settings(&app);
	bridge_set_text(&doc->bridge, "  foo\n  bar");
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 5 });
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_TRUE, R_MOD_ALT | R_MOD_SHIFT);
	Rwindow_inject_key(app.window, R_KEY_DOWN, R_FALSE, R_MOD_ALT | R_MOD_SHIFT);
	CHECK_INT(app_column_active(&app), 1);
	Rwindow_inject_key(app.window, R_KEY_ENTER, R_TRUE, 0);
	Rwindow_inject_key(app.window, R_KEY_ENTER, R_FALSE, 0);
	CHECK_INT(app_column_active(&app), 0);
	CHECK(strstr(Rtext_editor_get_text(doc->editor), "\n  bar") != NULL);
	app_shutdown(&app);
}

int main(void) {
	if (!test_init_raven()) {
		fprintf(stderr, "cannot start Raven headless\n");
		return 1;
	}
	test_selection_model();
	test_colmodel();
	test_app_column_insert_delete();
	test_app_column_clipboard();
	test_crlf_column();
	test_column_perf_10k();
	test_column_exit_keys();
	test_column_interactions();
	Rshutdown();
	return test_report("test_column");
}
