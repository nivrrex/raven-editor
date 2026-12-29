/* Line editing tests: pure transforms and app-level actions with undo. */
#include "test_util.h"
#include "app.h"
#include "lineedit.h"

static void push_lines(LineEditBlock* b, const char** lines, int count) {
	int i;
	lineedit_block_init(b);
	for (i = 0; i < count; i++) lineedit_block_push(b, lines[i]);
}

static void test_pure_transforms(void) {
	LineEditBlock b;
	char* joined;
	size_t len = 0;
	int out_first = 0, out_last = 0;

	/* delete lines */
	{
		const char* lines[] = { "one", "two", "three", "four" };
		push_lines(&b, lines, 4);
		CHECK_INT(lineedit_delete_lines(&b, 1, 2), 2);
		CHECK_INT(b.count, 2);
		joined = lineedit_block_join(&b, &len);
		CHECK_STR(joined, "one\nfour");
		free(joined);
		lineedit_block_free(&b);
	}
	/* duplicate lines */
	{
		const char* lines[] = { "a", "b", "c" };
		push_lines(&b, lines, 3);
		CHECK_INT(lineedit_duplicate_lines(&b, 1, 1, &out_first, &out_last), 1);
		CHECK_INT(out_first, 2);
		CHECK_INT(out_last, 2);
		CHECK_INT(b.count, 4);
		joined = lineedit_block_join(&b, &len);
		CHECK_STR(joined, "a\nb\nb\nc");
		free(joined);
		lineedit_block_free(&b);
	}
	/* duplicate a multi-line selection */
	{
		const char* lines[] = { "a", "b", "c", "d" };
		push_lines(&b, lines, 4);
		CHECK_INT(lineedit_duplicate_lines(&b, 0, 1, &out_first, &out_last), 2);
		CHECK_INT(out_first, 2);
		CHECK_INT(out_last, 3);
		joined = lineedit_block_join(&b, &len);
		CHECK_STR(joined, "a\nb\na\nb\nc\nd");
		free(joined);
		lineedit_block_free(&b);
	}
	/* move line up / down and boundaries */
	{
		const char* lines[] = { "a", "b", "c" };
		push_lines(&b, lines, 3);
		CHECK_INT(lineedit_move_lines(&b, 0, 0, -1, &out_first, &out_last), 0);
		CHECK_INT(lineedit_move_lines(&b, 2, 2, 1, &out_first, &out_last), 0);
		CHECK_INT(lineedit_move_lines(&b, 2, 2, -1, &out_first, &out_last), 1);
		CHECK_INT(out_first, 1);
		CHECK_INT(out_last, 1);
		joined = lineedit_block_join(&b, &len);
		CHECK_STR(joined, "a\nc\nb");
		free(joined);
		CHECK_INT(lineedit_move_lines(&b, 0, 0, 1, &out_first, &out_last), 1);
		CHECK_INT(out_first, 1);
		joined = lineedit_block_join(&b, &len);
		CHECK_STR(joined, "c\na\nb");
		free(joined);
		lineedit_block_free(&b);
	}
	/* toggle line comment: add, keep indentation, skip blank lines, remove */
	{
		const char* lines[] = { "  int a;", "", "\tint b;" };
		push_lines(&b, lines, 3);
		CHECK_INT(lineedit_toggle_comment(&b, "//"), 2);
		joined = lineedit_block_join(&b, &len);
		CHECK_STR(joined, "  // int a;\n\n\t// int b;");
		free(joined);
		/* toggling again removes the token and one following space */
		CHECK_INT(lineedit_toggle_comment(&b, "//"), 2);
		joined = lineedit_block_join(&b, &len);
		CHECK_STR(joined, "  int a;\n\n\tint b;");
		free(joined);
		/* a line that is already commented does not get a second marker */
		free(b.lines[0]);
		b.lines[0] = (char*)malloc(16);
		strcpy(b.lines[0], "  // int a;");
		CHECK_INT(lineedit_toggle_comment(&b, "//"), 1);
		joined = lineedit_block_join(&b, &len);
		CHECK_STR(joined, "  // int a;\n\n\t// int b;");
		free(joined);
		lineedit_block_free(&b);
	}
	/* toggle block comment */
	{
		const char* lines[] = { "  <a/>", "  <b/>" };
		push_lines(&b, lines, 2);
		CHECK_INT(lineedit_toggle_block_comment(&b, "<!--", "-->"), 2);
		joined = lineedit_block_join(&b, &len);
		CHECK_STR(joined, "  <!-- <a/> -->\n  <!-- <b/> -->");
		free(joined);
		CHECK_INT(lineedit_toggle_block_comment(&b, "<!--", "-->"), 2);
		joined = lineedit_block_join(&b, &len);
		CHECK_STR(joined, "  <a/>\n  <b/>");
		free(joined);
		lineedit_block_free(&b);
	}
	/* empty block */
	lineedit_block_init(&b);
	CHECK_INT(lineedit_delete_lines(&b, 0, 0), 0);
	CHECK_INT(lineedit_toggle_comment(&b, "//"), 0);
	lineedit_block_free(&b);
}

static const char* doc_text(App* app) {
	Document* doc = app_active_doc(app);
	if (!doc) return "";
	return Rtext_editor_get_text(doc->editor);
}

static void set_cursor(App* app, int line, int col) {
	Document* doc = app_active_doc(app);
	bridge_set_cursor(&doc->bridge, (EdPos){ line, col });
}

static void select_range(App* app, int l1, int c1, int l2, int c2) {
	Document* doc = app_active_doc(app);
	bridge_set_selection(&doc->bridge, (EdPos){ l1, c1 }, (EdPos){ l2, c2 });
}

static void test_app_line_actions(void) {
	App app;
	Document* doc;
	EdPos pos;

	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = app_new_tab(&app, "t");
	CHECK(doc != NULL);

	/* Ctrl+K delete line */
	bridge_set_text(&doc->bridge, "one\ntwo\nthree");
	set_cursor(&app, 1, 1);
	app_line_action(&app, "line.delete");
	CHECK_STR(doc_text(&app), "one\nthree");
	pos = bridge_get_cursor(&doc->bridge);
	CHECK_INT(pos.line, 1);
	CHECK_INT(pos.col, 0);
	/* one undo restores everything */
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "one\ntwo\nthree");
	bridge_redo(&doc->bridge);
	CHECK_STR(doc_text(&app), "one\nthree");

	/* delete the last line: removes the preceding newline */
	bridge_set_text(&doc->bridge, "one\ntwo\nthree");
	set_cursor(&app, 2, 0);
	app_line_action(&app, "line.delete");
	CHECK_STR(doc_text(&app), "one\ntwo");
	pos = bridge_get_cursor(&doc->bridge);
	CHECK_INT(pos.line, 1);
	CHECK_INT(pos.col, 3);
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "one\ntwo\nthree");

	/* delete all lines */
	bridge_set_text(&doc->bridge, "only");
	set_cursor(&app, 0, 2);
	app_line_action(&app, "line.delete");
	CHECK_STR(doc_text(&app), "");
	CHECK_INT(bridge_line_count(&doc->bridge), 1);
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "only");

	/* Ctrl+D duplicate line */
	bridge_set_text(&doc->bridge, "alpha\nbeta");
	set_cursor(&app, 0, 2);
	app_line_action(&app, "line.duplicate");
	CHECK_STR(doc_text(&app), "alpha\nalpha\nbeta");
	pos = bridge_get_cursor(&doc->bridge);
	CHECK_INT(pos.line, 1);
	CHECK_INT(pos.col, 2);
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "alpha\nbeta");

	/* duplicate the last line (no trailing newline) */
	bridge_set_text(&doc->bridge, "x\ny");
	set_cursor(&app, 1, 1);
	app_line_action(&app, "line.duplicate");
	CHECK_STR(doc_text(&app), "x\ny\ny");
	pos = bridge_get_cursor(&doc->bridge);
	CHECK_INT(pos.line, 2);
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "x\ny");

	/* Alt+PageUp / Alt+PageDown move line */
	bridge_set_text(&doc->bridge, "a\nb\nc");
	set_cursor(&app, 1, 1);
	app_line_action(&app, "line.move_up");
	CHECK_STR(doc_text(&app), "b\na\nc");
	pos = bridge_get_cursor(&doc->bridge);
	CHECK_INT(pos.line, 0);
	CHECK_INT(pos.col, 1);
	app_line_action(&app, "line.move_up"); /* at the top: no-op */
	CHECK_STR(doc_text(&app), "b\na\nc");
	app_line_action(&app, "line.move_down");
	CHECK_STR(doc_text(&app), "a\nb\nc");
	pos = bridge_get_cursor(&doc->bridge);
	CHECK_INT(pos.line, 1);
	app_line_action(&app, "line.move_down");
	CHECK_STR(doc_text(&app), "a\nc\nb");
	pos = bridge_get_cursor(&doc->bridge);
	CHECK_INT(pos.line, 2);
	app_line_action(&app, "line.move_down"); /* at the bottom: no-op */
	CHECK_STR(doc_text(&app), "a\nc\nb");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "a\nb\nc");

	/* move a multi-line selection */
	bridge_set_text(&doc->bridge, "1\n2\n3\n4");
	select_range(&app, 1, 0, 2, 1);
	app_line_action(&app, "line.move_up");
	CHECK_STR(doc_text(&app), "2\n3\n1\n4");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "1\n2\n3\n4");

	/* Ctrl+Shift+Delete: delete to end of line */
	bridge_set_text(&doc->bridge, "hello world\nsecond");
	set_cursor(&app, 0, 5);
	app_line_action(&app, "line.delete_to_eol");
	CHECK_STR(doc_text(&app), "hello\nsecond");
	pos = bridge_get_cursor(&doc->bridge);
	CHECK_INT(pos.line, 0);
	CHECK_INT(pos.col, 5);
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "hello world\nsecond");
	/* with a selection: deletes the selection */
	select_range(&app, 0, 0, 0, 5);
	app_line_action(&app, "line.delete_to_eol");
	CHECK_STR(doc_text(&app), " world\nsecond");

	/* Ctrl+Shift+Backspace: delete to start of line */
	bridge_set_text(&doc->bridge, "hello world\nsecond");
	set_cursor(&app, 0, 6);
	app_line_action(&app, "line.delete_to_bol");
	CHECK_STR(doc_text(&app), "world\nsecond");
	pos = bridge_get_cursor(&doc->bridge);
	CHECK_INT(pos.line, 0);
	CHECK_INT(pos.col, 0);
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "hello world\nsecond");

	/* Ctrl+/ toggle comment (C language -> //) */
	bridge_set_text(&doc->bridge, "  int a;\n  int b;");
	bridge_set_language(&doc->bridge, "C");
	strcpy(doc->language, "C");
	select_range(&app, 0, 0, 1, 8);
	app_line_action(&app, "line.toggle_comment");
	CHECK_STR(doc_text(&app), "  // int a;\n  // int b;");
	app_line_action(&app, "line.toggle_comment");
	CHECK_STR(doc_text(&app), "  int a;\n  int b;");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "  // int a;\n  // int b;");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "  int a;\n  int b;");

	/* plain text falls back to '#' */
	bridge_set_language(&doc->bridge, NULL);
	doc->language[0] = '\0';
	set_cursor(&app, 0, 0);
	app_line_action(&app, "line.toggle_comment");
	CHECK_STR(doc_text(&app), "  # int a;\n  int b;");

	/* block-comment language (XML) */
	bridge_set_text(&doc->bridge, "  <a/>");
	bridge_set_language(&doc->bridge, "XML");
	strcpy(doc->language, "XML");
	set_cursor(&app, 0, 0);
	app_line_action(&app, "line.toggle_comment");
	CHECK_STR(doc_text(&app), "  <!-- <a/> -->");
	app_line_action(&app, "line.toggle_comment");
	CHECK_STR(doc_text(&app), "  <a/>");

	app_shutdown(&app);
}

static void test_key_interception(void) {
	App app;
	Document* doc;
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = app_new_tab(&app, "keys");
	bridge_set_text(&doc->bridge, "one\ntwo\nthree\nfour");
	bridge_set_cursor(&doc->bridge, (EdPos){ 1, 0 });
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	Rwindow_inject_key(app.window, R_KEY_K, R_TRUE, R_MOD_CTRL);
	Rwindow_inject_key(app.window, R_KEY_K, R_FALSE, R_MOD_CTRL);
	CHECK_STR(doc_text(&app), "one\nthree\nfour");
	Rwindow_inject_key(app.window, R_KEY_D, R_TRUE, R_MOD_CTRL);
	Rwindow_inject_key(app.window, R_KEY_D, R_FALSE, R_MOD_CTRL);
	CHECK_STR(doc_text(&app), "one\nthree\nthree\nfour");
	Rwindow_inject_key(app.window, R_KEY_PAGE_UP, R_TRUE, R_MOD_ALT);
	Rwindow_inject_key(app.window, R_KEY_PAGE_UP, R_FALSE, R_MOD_ALT);
	CHECK_STR(doc_text(&app), "one\nthree\nthree\nfour");
	Rwindow_inject_key(app.window, R_KEY_PAGE_DOWN, R_TRUE, R_MOD_ALT);
	Rwindow_inject_key(app.window, R_KEY_PAGE_DOWN, R_FALSE, R_MOD_ALT);
	Rwindow_inject_key(app.window, R_KEY_PAGE_DOWN, R_TRUE, R_MOD_ALT);
	Rwindow_inject_key(app.window, R_KEY_PAGE_DOWN, R_FALSE, R_MOD_ALT);
	CHECK_STR(doc_text(&app), "one\nthree\nfour\nthree");
	app_shutdown(&app);
}

int main(void) {
	if (!test_init_raven()) {
		fprintf(stderr, "cannot start Raven headless\n");
		return 1;
	}
	test_pure_transforms();
	test_app_line_actions();
	test_key_interception();
	Rshutdown();
	return test_report("test_lineedit");
}
