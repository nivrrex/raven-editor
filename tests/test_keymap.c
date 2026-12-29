/* Keymap tests: defaults, parsing/formatting, conflicts, reserved chords, persistence, app binding. */
#include "test_util.h"
#include "app.h"
#include "keymap.h"

static void test_defaults(void) {
	Keymap km;
	char buf[64];
	keymap_init_defaults(&km);
	CHECK_INT(km.count, keymap_action_count());
	CHECK_INT(keymap_find_action("file.new") >= 0, 1);
	CHECK_INT(keymap_find_action("nope") < 0, 1);
	CHECK_INT(keymap_find_action("column.drag") >= 0, 1);

	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "file.new"), buf, sizeof(buf)), "Ctrl+N");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "file.save_as"), buf, sizeof(buf)), "Ctrl+Shift+S");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "line.delete"), buf, sizeof(buf)), "Ctrl+K");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "line.duplicate"), buf, sizeof(buf)), "Ctrl+D");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "line.move_up"), buf, sizeof(buf)), "Alt+PageUp");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "line.move_down"), buf, sizeof(buf)), "Alt+PageDown");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "line.delete_to_eol"), buf, sizeof(buf)), "Ctrl+Shift+Delete");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "line.delete_to_bol"), buf, sizeof(buf)), "Ctrl+Shift+Backspace");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "line.toggle_comment"), buf, sizeof(buf)), "Ctrl+/");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "edit.find"), buf, sizeof(buf)), "Ctrl+F");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "edit.replace"), buf, sizeof(buf)), "Ctrl+H");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "edit.goto_line"), buf, sizeof(buf)), "Ctrl+G");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "view.next_tab"), buf, sizeof(buf)), "Ctrl+Tab");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "view.prev_tab"), buf, sizeof(buf)), "Ctrl+Shift+Tab");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "file.quit"), buf, sizeof(buf)), "Ctrl+Q");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "edit.undo"), buf, sizeof(buf)), "Ctrl+Z");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "edit.redo"), buf, sizeof(buf)), "Ctrl+Y");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "edit.cut"), buf, sizeof(buf)), "Ctrl+X");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "edit.copy"), buf, sizeof(buf)), "Ctrl+C");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "edit.paste"), buf, sizeof(buf)), "Ctrl+V");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "edit.select_all"), buf, sizeof(buf)), "Ctrl+A");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "file.open"), buf, sizeof(buf)), "Ctrl+O");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "file.save"), buf, sizeof(buf)), "Ctrl+S");
	CHECK_STR(keymap_chord_to_string(keymap_chord_for(&km, "file.close"), buf, sizeof(buf)), "Ctrl+W");

	/* action lookup by chord */
	{
		KeyChord c = { R_KEY_S, R_MOD_CTRL | R_MOD_SHIFT };
		CHECK_STR(keymap_action_for_chord(&km, c), "file.save_as");
		c = (KeyChord){ R_KEY_UNKNOWN, 0 };
		CHECK(keymap_action_for_chord(&km, c) == NULL);
	}
	/* all default bindings are valid: no conflicts, no reserved chords */
	{
		char err[128];
		CHECK_INT(keymap_validate_all(&km, err, sizeof(err)), 1);
		CHECK_STR(err, "");
	}
}

static void test_parse_format(void) {
	static const char* samples[] = { "Ctrl+N", "Ctrl+Shift+S", "Alt+PageUp", "Ctrl+/", "Ctrl+Shift+Delete",
		"Ctrl+Shift+Backspace", "Ctrl+Space", "Ctrl+Tab", "Ctrl+Shift+Tab", "Ctrl+K", "Alt+F4" };
	size_t i;
	for (i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
		int ok = 0;
		char buf[64];
		KeyChord c = keymap_chord_from_string(samples[i], &ok);
		CHECK_INT(ok, 1);
		keymap_chord_to_string(c, buf, sizeof(buf));
		CHECK_STR(buf, samples[i]);
	}
	/* lowercase and aliases */
	{
		int ok = 0;
		KeyChord c = keymap_chord_from_string("ctrl+shift+s", &ok);
		CHECK_INT(ok, 1);
		CHECK_INT(c.key, R_KEY_S);
		CHECK_INT(c.mods, R_MOD_CTRL | R_MOD_SHIFT);
		c = keymap_chord_from_string("Esc", &ok);
		CHECK_INT(ok, 1);
		CHECK_INT(c.key, R_KEY_ESCAPE);
		c = keymap_chord_from_string("none", &ok);
		CHECK_INT(ok, 1);
		CHECK_INT(c.key, R_KEY_UNKNOWN);
	}
	/* invalid */
	{
		int ok = 1;
		keymap_chord_from_string("Ctrl+", &ok);
		CHECK_INT(ok, 0);
		keymap_chord_from_string("Hyper+N", &ok);
		CHECK_INT(ok, 0);
		keymap_chord_from_string("Ctrl+NoSuchKey", &ok);
		CHECK_INT(ok, 0);
	}
}

static void test_bind_conflict_reserved(void) {
	Keymap km;
	char conflict[64];
	char detail[160];
	KeymapStatus st;
	keymap_init_defaults(&km);

	/* conflict with another action in the same (window) scope */
	st = keymap_bind(&km, "line.duplicate", (KeyChord){ R_KEY_K, R_MOD_CTRL }, conflict, sizeof(conflict));
	CHECK_INT(st, KEYMAP_ERR_CONFLICT);
	CHECK_STR(conflict, "line.delete");
	CHECK_INT(keymap_chord_for(&km, "line.duplicate").key, R_KEY_D);

	st = keymap_bind(&km, "file.new", (KeyChord){ R_KEY_S, R_MOD_CTRL }, conflict, sizeof(conflict));
	CHECK_INT(st, KEYMAP_ERR_CONFLICT);
	CHECK_STR(conflict, "file.save");

	/* reserved system shortcuts can never be bound */
	st = keymap_bind(&km, "file.new", (KeyChord){ R_KEY_F4, R_MOD_ALT }, conflict, sizeof(conflict));
	CHECK_INT(st, KEYMAP_ERR_RESERVED);
	st = keymap_bind(&km, "file.new", (KeyChord){ R_KEY_TAB, R_MOD_ALT }, conflict, sizeof(conflict));
	CHECK_INT(st, KEYMAP_ERR_RESERVED);
	st = keymap_bind(&km, "file.new", (KeyChord){ R_KEY_DELETE, R_MOD_CTRL | R_MOD_ALT }, conflict, sizeof(conflict));
	CHECK_INT(st, KEYMAP_ERR_RESERVED);
	st = keymap_bind(&km, "file.new", (KeyChord){ R_KEY_L, R_MOD_SUPER }, conflict, sizeof(conflict));
	CHECK_INT(st, KEYMAP_ERR_RESERVED);
	st = keymap_bind(&km, "file.new", (KeyChord){ R_KEY_PRINT_SCREEN, 0 }, conflict, sizeof(conflict));
	CHECK_INT(st, KEYMAP_ERR_RESERVED);
	CHECK_INT(keymap_chord_for(&km, "file.new").key, R_KEY_N);

	/* unknown action / fixed action */
	st = keymap_bind(&km, "no.such.action", (KeyChord){ R_KEY_F5, 0 }, conflict, sizeof(conflict));
	CHECK_INT(st, KEYMAP_ERR_UNKNOWN_ACTION);
	st = keymap_bind(&km, "column.drag", (KeyChord){ R_KEY_F5, 0 }, conflict, sizeof(conflict));
	CHECK_INT(st, KEYMAP_ERR_UNKNOWN_ACTION);

	/* successful rebind */
	st = keymap_bind(&km, "file.new", (KeyChord){ R_KEY_N, R_MOD_CTRL | R_MOD_ALT }, conflict, sizeof(conflict));
	CHECK_INT(st, KEYMAP_OK);
	CHECK_INT(keymap_chord_for(&km, "file.new").key, R_KEY_N);
	CHECK_INT(keymap_chord_for(&km, "file.new").mods, R_MOD_CTRL | R_MOD_ALT);
	/* old chord is free again */
	CHECK(keymap_action_for_chord(&km, (KeyChord){ R_KEY_N, R_MOD_CTRL }) == NULL);

	/* unbinding frees a chord for another action */
	CHECK_INT(keymap_apply_kv(&km, "line.duplicate", "none", detail, sizeof(detail)), KEYMAP_OK);
	CHECK_INT(keymap_chord_for(&km, "line.duplicate").key, R_KEY_UNKNOWN);
	st = keymap_bind(&km, "file.close", (KeyChord){ R_KEY_D, R_MOD_CTRL }, conflict, sizeof(conflict));
	CHECK_INT(st, KEYMAP_OK);

	/* reset restores defaults */
	keymap_reset_action(&km, "file.new");
	CHECK_INT(keymap_chord_for(&km, "file.new").key, R_KEY_N);
	CHECK_INT(keymap_chord_for(&km, "file.new").mods, R_MOD_CTRL);
	CHECK_INT(keymap_chord_for(&km, "file.close").key, R_KEY_D);
	keymap_reset_action(&km, "file.close");
	CHECK_INT(keymap_chord_for(&km, "file.close").key, R_KEY_W);

	/* kv validation messages */
	CHECK_INT(keymap_apply_kv(&km, "nope", "Ctrl+N", detail, sizeof(detail)), KEYMAP_ERR_UNKNOWN_ACTION);
	CHECK(detail[0] != '\0');
	CHECK_INT(keymap_apply_kv(&km, "file.new", "Ctrl+", detail, sizeof(detail)), KEYMAP_ERR_PARSE);
	CHECK(detail[0] != '\0');
	CHECK_INT(keymap_apply_kv(&km, "file.new", "Alt+F4", detail, sizeof(detail)), KEYMAP_ERR_RESERVED);
	CHECK(detail[0] != '\0');
	CHECK_INT(keymap_apply_kv(&km, "file.new", "Ctrl+S", detail, sizeof(detail)), KEYMAP_ERR_CONFLICT);
	CHECK(strstr(detail, "file.save") != NULL);
	CHECK_INT(keymap_apply_kv(&km, "file.new", "Ctrl+N", detail, sizeof(detail)), KEYMAP_OK);
	CHECK_STR(detail, "");

	/* validate_all catches a hand-made duplicate */
	keymap_init_defaults(&km);
	km.chords[keymap_find_action("file.close")] = km.chords[keymap_find_action("file.new")];
	{
		char err[128];
		CHECK_INT(keymap_validate_all(&km, err, sizeof(err)), 0);
		CHECK(strstr(err, "conflict") != NULL);
	}
}

static void test_serialize_roundtrip(void) {
	Keymap km, loaded;
	char buffer[4096];
	char detail[160];
	char* line;
	char* save = NULL;
	int ok = 1;

	keymap_init_defaults(&km);
	CHECK_INT(keymap_apply_kv(&km, "line.delete", "Ctrl+L", detail, sizeof(detail)), KEYMAP_OK);
	CHECK_INT(keymap_apply_kv(&km, "file.new", "Ctrl+Alt+N", detail, sizeof(detail)), KEYMAP_OK);
	CHECK_INT(keymap_apply_kv(&km, "edit.redo", "none", detail, sizeof(detail)), KEYMAP_OK);
	CHECK(keymap_serialize(&km, buffer, sizeof(buffer)) > 0);
	CHECK(strstr(buffer, "line.delete=Ctrl+L\n") != NULL);
	CHECK(strstr(buffer, "file.new=Ctrl+Alt+N\n") != NULL);
	CHECK(strstr(buffer, "edit.redo=none\n") != NULL);

	keymap_init_defaults(&loaded);
	for (line = strtok_r(buffer, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
		char* eq = strchr(line, '=');
		if (!eq) { ok = 0; break; }
		*eq = '\0';
		if (keymap_apply_kv(&loaded, line, eq + 1, detail, sizeof(detail)) != KEYMAP_OK) ok = 0;
	}
	CHECK_INT(ok, 1);
	CHECK_INT(loaded.chords[keymap_find_action("line.delete")].key, R_KEY_L);
	CHECK_INT(loaded.chords[keymap_find_action("file.new")].key, R_KEY_N);
	CHECK_INT(loaded.chords[keymap_find_action("file.new")].mods, R_MOD_CTRL | R_MOD_ALT);
	CHECK_INT(loaded.chords[keymap_find_action("edit.redo")].key, R_KEY_UNKNOWN);
	CHECK_INT(loaded.chords[keymap_find_action("file.save")].key, R_KEY_S);
}

/* ---------------------------------------------------------------------------
 *  App integration: rebinding changes injected key behaviour
 * ------------------------------------------------------------------------- */

static const char* doc_text(App* app) {
	Document* doc = app_active_doc(app);
	return doc ? Rtext_editor_get_text(doc->editor) : "";
}

static void press(App* app, RKey key, Ruint mods) {
	Rwindow_inject_key(app->window, key, R_TRUE, mods);
	Rwindow_inject_key(app->window, key, R_FALSE, mods);
}

static void test_app_binding(void) {
	App app;
	Document* doc;
	char detail[160];

	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = app_new_tab(&app, "keys");
	CHECK_INT(app.doc_count, 1);
	bridge_set_text(&doc->bridge, "one\ntwo\nthree");
	bridge_set_cursor(&doc->bridge, (EdPos){ 1, 0 });
	Rwidget_focus(doc->editor);
	Rdraw_frame();

	/* default: Ctrl+N opens a new tab (window shortcut, editor lets it through) */
	press(&app, R_KEY_N, R_MOD_CTRL);
	CHECK_INT(app.doc_count, 2);
	app_close_doc(&app, app.active);
	CHECK_INT(app.doc_count, 1);
	doc = app_active_doc(&app);
	bridge_set_cursor(&doc->bridge, (EdPos){ 1, 0 });
	Rwidget_focus(doc->editor);
	Rdraw_frame();

	/* rebind file.new to Ctrl+Alt+N: old chord does nothing, new chord works */
	CHECK_INT(app_rebind_action(&app, "file.new", "Ctrl+Alt+N", detail, sizeof(detail)), KEYMAP_OK);
	press(&app, R_KEY_N, R_MOD_CTRL);
	CHECK_INT(app.doc_count, 1);
	press(&app, R_KEY_N, R_MOD_CTRL | R_MOD_ALT);
	CHECK_INT(app.doc_count, 2);
	app_close_doc(&app, app.active);
	doc = app_active_doc(&app);
	Rwidget_focus(doc->editor);
	Rdraw_frame();

	/* rebind line.delete to Ctrl+L: Ctrl+L deletes the line, Ctrl+K does nothing */
	CHECK_INT(app_rebind_action(&app, "line.delete", "Ctrl+L", detail, sizeof(detail)), KEYMAP_OK);
	bridge_set_text(&doc->bridge, "one\ntwo\nthree");
	bridge_set_cursor(&doc->bridge, (EdPos){ 1, 0 });
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	press(&app, R_KEY_K, R_MOD_CTRL);
	CHECK_STR(doc_text(&app), "one\ntwo\nthree");
	press(&app, R_KEY_L, R_MOD_CTRL);
	CHECK_STR(doc_text(&app), "one\nthree");

	/* conflict through app_rebind_action is rejected and leaves the binding */
	CHECK_INT(app_rebind_action(&app, "line.duplicate", "Ctrl+S", detail, sizeof(detail)), KEYMAP_ERR_CONFLICT);
	CHECK_INT(keymap_chord_for(&app.keymap, "line.duplicate").key, R_KEY_D);
	CHECK(strstr(detail, "file.save") != NULL);

	/* reset brings defaults back */
	app_reset_keymap(&app);
	bridge_set_text(&doc->bridge, "one\ntwo\nthree");
	bridge_set_cursor(&doc->bridge, (EdPos){ 1, 0 });
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	press(&app, R_KEY_K, R_MOD_CTRL);
	CHECK_STR(doc_text(&app), "one\nthree");

	app_shutdown(&app);
}

int main(void) {
	test_defaults();
	test_parse_format();
	test_bind_conflict_reserved();
	test_serialize_roundtrip();
	if (!test_init_raven()) {
		fprintf(stderr, "cannot start Raven headless\n");
		return 1;
	}
	test_app_binding();
	Rshutdown();
	return test_report("test_keymap");
}
