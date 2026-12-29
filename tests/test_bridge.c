/* EditorBridge tests: pure column helpers and Raven-backed editor operations (headless). */
#include "test_util.h"
#include "editor_bridge.h"

static void test_visual_columns(void) {
	CHECK_INT(bridge_next_tab_stop(0, 4), 4);
	CHECK_INT(bridge_next_tab_stop(3, 4), 4);
	CHECK_INT(bridge_next_tab_stop(4, 4), 8);
	CHECK_INT(bridge_next_tab_stop(5, 8), 8);

	CHECK_INT(bridge_offset_to_visual("abc", 0, 4), 0);
	CHECK_INT(bridge_offset_to_visual("abc", 3, 4), 3);
	CHECK_INT(bridge_offset_to_visual("\tabc", 1, 4), 4);
	CHECK_INT(bridge_offset_to_visual("\tabc", 4, 4), 7);
	CHECK_INT(bridge_offset_to_visual("a\tb", 2, 4), 4);
	CHECK_INT(bridge_offset_to_visual("a\tb", 3, 4), 5);
	/* UTF-8: two-byte e-acute is one visual column */
	CHECK_INT(bridge_offset_to_visual("h\xC3\xA9llo", 3, 4), 2);
	CHECK_INT(bridge_offset_to_visual("h\xC3\xA9llo", 6, 4), 5);
	/* an offset inside a UTF-8 sequence counts the character once */
	CHECK_INT(bridge_offset_to_visual("h\xC3\xA9llo", 2, 4), 2);
	/* 3-byte and 4-byte code points */
	CHECK_INT(bridge_offset_to_visual("\xE4\xB8\xADx", 3, 4), 1);
	CHECK_INT(bridge_offset_to_visual("\xF0\x9F\x98\x80y", 4, 4), 1);

	CHECK_INT(bridge_visual_to_offset("\tabc", 0, 4), 0);
	CHECK_INT(bridge_visual_to_offset("\tabc", 3, 4), 0);
	CHECK_INT(bridge_visual_to_offset("\tabc", 4, 4), 1);
	CHECK_INT(bridge_visual_to_offset("\tabc", 5, 4), 2);
	CHECK_INT(bridge_visual_to_offset("\tabc", 99, 4), 4);
	CHECK_INT(bridge_visual_to_offset("h\xC3\xA9llo", 2, 4), 3);
	/* a stray CR is zero-width in both directions */
	CHECK_INT(bridge_offset_to_visual("a\rb", 3, 4), 2);
	CHECK_INT(bridge_visual_to_offset("a\rb", 2, 4), 3);
	CHECK_INT(bridge_visual_to_offset("h\xC3\xA9llo", 1, 4), 1);
	CHECK_INT(bridge_visual_width("h\xC3\xA9llo", 4), 5);
	CHECK_INT(bridge_visual_width("a\tb", 4), 5);
}

static void test_editor_ops(void) {
	char xml[] = "<Window Width=\"400\" Height=\"300\"><TextEditor Name=\"e\"/></Window>";
	Rid window = Rwindow_create_from_xml(xml, strlen(xml));
	Rid editor = Rwidget_find(window, "e");
	EditorBridge b;
	EdPos from, to;
	CHECK(window != R_INVALID_ID);
	CHECK(editor != R_INVALID_ID);
	bridge_init(&b, editor);
	CHECK(bridge_is_valid(&b));

	bridge_set_text(&b, "alpha\nbeta\ngamma");
	CHECK_INT(bridge_line_count(&b), 3);
	CHECK_STR(bridge_line(&b, 1), "beta");
	CHECK_INT(bridge_line_length(&b, 0), 5);

	/* selection */
	CHECK_INT(bridge_get_selection(&b, &from, &to), 0);
	bridge_set_selection(&b, (EdPos){0, 1}, (EdPos){1, 2});
	CHECK_INT(bridge_get_selection(&b, &from, &to), 1);
	CHECK_INT(from.line, 0); CHECK_INT(from.col, 1);
	CHECK_INT(to.line, 1); CHECK_INT(to.col, 2);
	{
		char* sel = bridge_get_selected_text_copy(&b);
		CHECK_STR(sel, "lpha\nbe");
		free(sel);
	}

	/* replace range is one undo step */
	bridge_replace_range(&b, (EdPos){0, 0}, (EdPos){0, 5}, "ALPHA");
	CHECK_STR(bridge_line(&b, 0), "ALPHA");
	CHECK(bridge_can_undo(&b));
	bridge_undo(&b);
	CHECK_STR(bridge_line(&b, 0), "alpha");
	bridge_redo(&b);
	CHECK_STR(bridge_line(&b, 0), "ALPHA");

	/* batch replace: three lines, one undo */
	{
		BridgeEdit edits[3];
		edits[0].from = (EdPos){0, 0}; edits[0].to = (EdPos){0, 5}; edits[0].text = "one";
		edits[1].from = (EdPos){1, 0}; edits[1].to = (EdPos){1, 4}; edits[1].text = "two!";
		edits[2].from = (EdPos){2, 0}; edits[2].to = (EdPos){2, 5}; edits[2].text = "three";
		CHECK_INT(bridge_batch_replace(&b, edits, 3), 3);
		CHECK_STR(bridge_line(&b, 0), "one");
		CHECK_STR(bridge_line(&b, 1), "two!");
		CHECK_STR(bridge_line(&b, 2), "three");
		bridge_undo(&b);
		CHECK_STR(bridge_line(&b, 0), "ALPHA");
		CHECK_STR(bridge_line(&b, 1), "beta");
		CHECK_STR(bridge_line(&b, 2), "gamma");
		bridge_redo(&b);
		CHECK_STR(bridge_line(&b, 1), "two!");
	}

	/* multi-cursor selections */
	{
		BridgeLineSel sels[3];
		sels[0].anchor = (EdPos){0, 0}; sels[0].caret = (EdPos){0, 3};
		sels[1].anchor = (EdPos){1, 0}; sels[1].caret = (EdPos){1, 3};
		sels[2].anchor = (EdPos){2, 0}; sels[2].caret = (EdPos){2, 3};
		CHECK_INT(bridge_set_line_selections(&b, sels, 3, 0), 1);
		CHECK_INT(bridge_cursor_count(&b), 3);
		{
			EdPos caret, anchor;
			CHECK_INT(bridge_get_cursor_at(&b, 1, &caret, &anchor), 1);
			CHECK_INT(caret.line, 1);
			CHECK_INT(anchor.line, 1);
		}
		/* typing replaces all three selections in one undo step */
		bridge_insert(&b, "X");
		CHECK_STR(bridge_line(&b, 0), "X");
		CHECK_STR(bridge_line(&b, 1), "X!");
		CHECK_STR(bridge_line(&b, 2), "Xee");
		bridge_undo(&b);
		CHECK_STR(bridge_line(&b, 0), "one");
		CHECK_STR(bridge_line(&b, 1), "two!");
		bridge_clear_extra_cursors(&b);
		CHECK_INT(bridge_cursor_count(&b), 1);
	}

	/* delete selection + insert */
	bridge_set_selection(&b, (EdPos){0, 0}, (EdPos){0, 3});
	bridge_delete_selection(&b);
	CHECK_STR(bridge_line(&b, 0), "");
	bridge_insert(&b, "zz");
	CHECK_STR(bridge_line(&b, 0), "zz");

	/* search through the bridge (Raven's own find engine) */
	bridge_set_text(&b, "foo bar foo baz foo");
	bridge_set_search(&b, "foo", 0);
	CHECK_INT(bridge_get_match_count(&b), 3);
	CHECK_INT(bridge_find_next(&b), 1);
	CHECK_INT(bridge_replace_all(&b, "qux"), 3);
	CHECK_STR(bridge_line(&b, 0), "qux bar qux baz qux");
	bridge_undo(&b);
	CHECK_STR(bridge_line(&b, 0), "foo bar foo baz foo");

	/* options do not crash on a valid editor */
	bridge_set_word_wrap(&b, 1);
	bridge_set_line_numbers(&b, 1);
	bridge_set_tab_size(&b, 8);
	bridge_set_tab_inserts_spaces(&b, 1);
	bridge_set_language(&b, "C");
	bridge_set_completion(&b, 0);

	bridge_detach(&b);
	CHECK(!bridge_is_valid(&b));
	Rwindow_destroy(window);
}

int main(void) {
	if (!test_init_raven()) {
		fprintf(stderr, "cannot start Raven headless\n");
		return 1;
	}
	test_visual_columns();
	test_editor_ops();
	Rshutdown();
	return test_report("test_bridge");
}
