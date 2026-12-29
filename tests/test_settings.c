/* Settings tests: defaults, INI roundtrip, corrupt/partial fallback, app integration. */
#include "test_util.h"
#include "app.h"
#include "settings.h"

#include <unistd.h>
#include <sys/stat.h>

static void make_dir(char* out, size_t cap, const char* name) {
	snprintf(out, cap, "/tmp/raven-editor-settings-%ld-%s", (long)getpid(), name);
}

static int write_text(const char* path, const char* text, size_t size) {
	FILE* f = fopen(path, "wb");
	size_t written;
	if (!f) return 0;
	written = size ? fwrite(text, 1, size, f) : 0;
	fclose(f);
	return written == size;
}

static void test_defaults(void) {
	Settings s;
	settings_defaults(&s);
	CHECK_INT(s.indent_width, 4);
	CHECK_INT(s.indent_type, 0);
	CHECK_INT(s.tab_width, 4);
	CHECK_INT(s.auto_indent, 1);
	CHECK_INT(s.word_wrap, 0);
	CHECK_INT(s.line_numbers, 1);
	CHECK_INT(s.indent_guides, 0);
	CHECK_INT(s.show_eol, 1);
	CHECK_INT(s.column_pad_short, 1);
	CHECK_INT(s.mmap_threshold_mb, 16);
	CHECK_INT(s.enable_mimalloc, 0);
	CHECK_INT(s.enable_stringzilla, 0);
	CHECK_INT(s.language, 0);
	CHECK_INT(s.theme, 0);
	CHECK_INT(s.encoding, 0);
	CHECK_STR(s.font_family, "");
	CHECK_INT(s.font_size, 13);
	CHECK_INT(s.ui_scale, 0);
	CHECK_INT(s.window_mode, 0);
	CHECK_INT(s.renderer, 0);
	CHECK_INT(s.remember_window_size, 1);
	CHECK_INT(s.window_width, 1000);
	CHECK_INT(s.window_height, 660);
	CHECK_INT(s.warning_count, 0);
	{
		Settings tmp;
		settings_defaults(&tmp);
		CHECK_INT(settings_set_int(&tmp, "window_width", "399"), 0);
		CHECK_INT(settings_set_int(&tmp, "window_width", "7681"), 0);
		CHECK_INT(settings_set_int(&tmp, "window_height", "299"), 0);
		CHECK_INT(settings_set_int(&tmp, "window_height", "4321"), 0);
		CHECK_INT(settings_set_int(&tmp, "renderer", "software"), 1);
		CHECK_INT(tmp.renderer, 0);
		CHECK_INT(settings_set_int(&tmp, "renderer", "vulkan"), 1);
		CHECK_INT(tmp.renderer, 1);
		CHECK_INT(settings_set_int(&tmp, "renderer", "bogus"), 0);
		CHECK_INT(tmp.renderer, 1);
		CHECK_INT(settings_set_int(&tmp, "window_width", "1200"), 1);
		CHECK_INT(settings_set_int(&tmp, "window_height", "800"), 1);
		CHECK_INT(tmp.window_width, 1200);
		CHECK_INT(tmp.window_height, 800);
	}
	CHECK_INT(keymap_chord_for(&s.keymap, "file.new").key, R_KEY_N);
	CHECK_INT(keymap_chord_for(&s.keymap, "line.delete").mods, R_MOD_CTRL);
}

static void test_paths(void) {
	char path[1024];
	setenv("XDG_CONFIG_HOME", "/tmp/xdg-test", 1);
	CHECK_INT(settings_config_path(path, sizeof(path)), 1);
	CHECK_STR(path, "/tmp/xdg-test/raven-editor/config.ini");
	unsetenv("XDG_CONFIG_HOME");
	setenv("HOME", "/tmp/home-test", 1);
	CHECK_INT(settings_config_path(path, sizeof(path)), 1);
	CHECK_STR(path, "/tmp/home-test/.config/raven-editor/config.ini");
}

static void test_roundtrip(void) {
	Settings s, loaded;
	char path[256], dir[256];
	size_t len = 0;
	char* ini;
	make_dir(dir, sizeof(dir), "round");
	snprintf(path, sizeof(path), "%s/config.ini", dir);
	settings_defaults(&s);
	s.indent_width = 2;
	s.indent_type = 1;
	s.tab_width = 8;
	s.auto_indent = 0;
	s.word_wrap = 1;
	s.line_numbers = 0;
	s.indent_guides = 1;
	s.show_eol = 0;
	s.column_pad_short = 0;
	s.mmap_threshold_mb = 64;
	s.enable_mimalloc = 1;
	s.enable_stringzilla = 1;
	s.language = 2;
	s.theme = 2;
	s.encoding = 1;
	strcpy(s.font_family, "Roboto");
	s.font_size = 18;
	s.ui_scale = 150;
	s.window_mode = 1;
	s.renderer = 1;
	s.remember_window_size = 0;
	s.window_width = 1280;
	s.window_height = 800;
	keymap_bind(&s.keymap, "line.delete", (KeyChord){ R_KEY_L, R_MOD_CTRL }, NULL, 0);
	keymap_bind(&s.keymap, "edit.redo", (KeyChord){ R_KEY_UNKNOWN, 0 }, NULL, 0);
	ini = settings_to_ini(&s, &len);
	CHECK(ini != NULL);
	CHECK(strstr(ini, "indent_width=2\n") != NULL);
	CHECK(strstr(ini, "indent_type=tabs\n") != NULL);
	CHECK(strstr(ini, "language=en\n") != NULL);
	CHECK(strstr(ini, "theme=dark\n") != NULL);
	CHECK(strstr(ini, "font_family=Roboto\n") != NULL);
	CHECK(strstr(ini, "font_size=18\n") != NULL);
	CHECK(strstr(ini, "ui_scale=150\n") != NULL);
	CHECK(strstr(ini, "window_mode=single\n") != NULL);
	CHECK(strstr(ini, "renderer=vulkan\n") != NULL);
	CHECK(strstr(ini, "remember_window_size=false\n") != NULL);
	CHECK(strstr(ini, "window_width=1280\n") != NULL);
	CHECK(strstr(ini, "window_height=800\n") != NULL);
	CHECK(strstr(ini, "encoding=gbk\n") != NULL);
	CHECK(strstr(ini, "tab_width=8\n") != NULL);
	CHECK(strstr(ini, "auto_indent=false\n") != NULL);
	CHECK(strstr(ini, "mmap_threshold_mb=64\n") != NULL);
	CHECK(strstr(ini, "line.delete=Ctrl+L\n") != NULL);
	CHECK(strstr(ini, "edit.redo=none\n") != NULL);
	CHECK_INT(settings_save_file(&s, path), 1);
	free(ini);

	CHECK_INT(settings_load_file(&loaded, path), SETTINGS_LOAD_OK);
	CHECK_INT(loaded.indent_width, 2);
	CHECK_INT(loaded.indent_type, 1);
	CHECK_INT(loaded.tab_width, 8);
	CHECK_INT(loaded.auto_indent, 0);
	CHECK_INT(loaded.word_wrap, 1);
	CHECK_INT(loaded.line_numbers, 0);
	CHECK_INT(loaded.indent_guides, 1);
	CHECK_INT(loaded.show_eol, 0);
	CHECK_INT(loaded.column_pad_short, 0);
	CHECK_INT(loaded.mmap_threshold_mb, 64);
	CHECK_INT(loaded.enable_mimalloc, 1);
	CHECK_INT(loaded.enable_stringzilla, 1);
	CHECK_INT(loaded.language, 2);
	CHECK_INT(loaded.theme, 2);
	CHECK_INT(loaded.encoding, 1);
	CHECK_STR(loaded.font_family, "Roboto");
	CHECK_INT(loaded.font_size, 18);
	CHECK_INT(loaded.ui_scale, 150);
	CHECK_INT(loaded.window_mode, 1);
	CHECK_INT(loaded.renderer, 1);
	CHECK_INT(loaded.remember_window_size, 0);
	CHECK_INT(loaded.window_width, 1280);
	CHECK_INT(loaded.window_height, 800);
	CHECK_INT(keymap_chord_for(&loaded.keymap, "line.delete").key, R_KEY_L);
	CHECK_INT(keymap_chord_for(&loaded.keymap, "edit.redo").key, R_KEY_UNKNOWN);
	CHECK_INT(keymap_chord_for(&loaded.keymap, "file.new").key, R_KEY_N);
	CHECK_INT(loaded.warning_count, 0);
	remove(path);
	rmdir(dir);
}

static void test_missing_corrupt_partial(void) {
	Settings s;
	char path[256], dir[256];
	make_dir(dir, sizeof(dir), "bad");
	mkdir(dir, 0700);
	snprintf(path, sizeof(path), "%s/config.ini", dir);
	CHECK_INT(settings_load_file(&s, "/tmp/definitely-missing-raven-editor.ini"), SETTINGS_LOAD_MISSING);
	CHECK_INT(s.indent_width, 4);
	CHECK_INT(s.loaded_from_file, 0);

	/* corrupt: a line without '=' */
	CHECK(write_text(path, "this is not ini\n", 16));
	CHECK_INT(settings_load_file(&s, path), SETTINGS_LOAD_CORRUPT);
	CHECK_INT(s.indent_width, 4);
	CHECK_INT(s.warning_count, 1);
	CHECK(strstr(s.warnings, "corrupted") != NULL);

	/* corrupt: binary data */
	{
		const char bin[] = "indent_width=8\0auto_indent=0\n";
		CHECK(write_text(path, bin, sizeof(bin) - 1));
		CHECK_INT(settings_load_file(&s, path), SETTINGS_LOAD_CORRUPT);
		CHECK_INT(s.indent_width, 4);
		CHECK(strstr(s.warnings, "corrupted") != NULL);
	}
	/* corrupt: bad section header */
	CHECK(write_text(path, "[editor\nindent_width=8\n", 23));
	CHECK_INT(settings_load_file(&s, path), SETTINGS_LOAD_CORRUPT);
	CHECK_INT(s.indent_width, 4);

	/* partial: valid entries applied, invalid kept at default, warnings recorded */
	{
		const char text[] =
			"[editor]\n"
			"indent_width=99\n"
			"tab_width=8\n"
			"indent_type=tabs\n"
			"auto_indent=maybe\n"
			"line_numbers=false\n"
			"unknown_key=1\n"
			"[shortcuts]\n"
			"line.delete=Ctrl+L\n"
			"file.new=Alt+F4\n"
			"line.duplicate=Ctrl+N\n"
			"no.such.action=Ctrl+J\n"
			"edit.find=Ctrl+\n";
		CHECK(write_text(path, text, sizeof(text) - 1));
		CHECK_INT(settings_load_file(&s, path), SETTINGS_LOAD_PARTIAL);
		CHECK_INT(s.indent_width, 4); /* invalid -> default */
		CHECK_INT(s.tab_width, 8);
		CHECK_INT(s.indent_type, 1);
		CHECK_INT(s.auto_indent, 1); /* invalid -> default */
		CHECK_INT(s.line_numbers, 0);
		CHECK(s.warning_count >= 5);
		CHECK(strstr(s.warnings, "indent_width") != NULL);
		CHECK(strstr(s.warnings, "reserved") != NULL);
		CHECK(strstr(s.warnings, "conflicts") != NULL);
		CHECK_INT(keymap_chord_for(&s.keymap, "line.delete").key, R_KEY_L);
		CHECK_INT(keymap_chord_for(&s.keymap, "file.new").key, R_KEY_N); /* reserved rejected */
		CHECK_INT(keymap_chord_for(&s.keymap, "file.new").mods, R_MOD_CTRL);
		CHECK_INT(keymap_chord_for(&s.keymap, "line.duplicate").key, R_KEY_D); /* conflict rejected */
		CHECK_INT(keymap_chord_for(&s.keymap, "edit.find").key, R_KEY_F); /* parse error rejected */
		CHECK_INT(s.keymap.chords[keymap_find_action("edit.find")].mods, R_MOD_CTRL);
	}
	/* comments and blank lines are fine */
	{
		const char text[] = "; comment\n# another\n\n[editor]\nindent_width=6\n\n[shortcuts]\nfile.new=Ctrl+Alt+N\n";
		CHECK(write_text(path, text, sizeof(text) - 1));
		CHECK_INT(settings_load_file(&s, path), SETTINGS_LOAD_OK);
		CHECK_INT(s.indent_width, 6);
		CHECK_INT(keymap_chord_for(&s.keymap, "file.new").mods, R_MOD_CTRL | R_MOD_ALT);
	}
	/* removed auto-completion keys/shortcut from old configs are ignored silently */
	{
		const char text[] = "[editor]\ncompletion_auto=false\ncompletion_delay_ms=350\nindent_width=7\n"
			"[shortcuts]\nedit.complete=Ctrl+Space\nline.delete=Ctrl+L\n";
		CHECK(write_text(path, text, sizeof(text) - 1));
		CHECK_INT(settings_load_file(&s, path), SETTINGS_LOAD_OK);
		CHECK_INT(s.indent_width, 7);
		CHECK_INT(s.warning_count, 0);
		CHECK_INT(keymap_chord_for(&s.keymap, "line.delete").key, R_KEY_L);
	}
	/* invalid values through setters */
	settings_defaults(&s);
	CHECK_INT(settings_set_int(&s, "indent_width", "0"), 0);
	CHECK_INT(settings_set_int(&s, "indent_width", "17"), 0);
	CHECK_INT(settings_set_int(&s, "indent_width", "abc"), 0);
	CHECK_INT(settings_set_int(&s, "indent_width", "8"), 1);
	CHECK_INT(settings_set_int(&s, "mmap_threshold_mb", "-1"), 0);
	CHECK_INT(settings_set_int(&s, "mmap_threshold_mb", "0"), 1);
	CHECK_INT(settings_set_int(&s, "indent_type", "spaces"), 1);
	CHECK_INT(settings_set_int(&s, "indent_type", "mixed"), 0);
	CHECK_INT(settings_set_bool(&s, "word_wrap", "yes"), 1);
	CHECK_INT(settings_set_bool(&s, "word_wrap", "nope"), 0);
	remove(path);
	rmdir(dir);
}

static const char* doc_text(App* app) {
	Document* doc = app_active_doc(app);
	return doc ? Rtext_editor_get_text(doc->editor) : "";
}

static void test_app_settings(void) {
	App app;
	Document* doc;
	char dir[256], cfgdir[256], cfgpath[256];
	make_dir(dir, sizeof(dir), "app");
	snprintf(cfgdir, sizeof(cfgdir), "%s/raven-editor", dir);
	snprintf(cfgpath, sizeof(cfgpath), "%s/config.ini", cfgdir);
	/* make sure the config directory exists for the first load (missing file case) */
	{
		char cmd[600];
		snprintf(cmd, sizeof(cmd), "mkdir -p '%s'", cfgdir);
		CHECK_INT(system(cmd), 0);
	}
	setenv("XDG_CONFIG_HOME", dir, 1);
	remove(cfgpath);

	CHECK(app_init(&app, 1));
	app_load_settings(&app);
	CHECK_INT(app.show_line_numbers, 1);
	CHECK_INT(app.word_wrap, 0);
	CHECK_INT(app.tab_width, 4);
	CHECK_INT(app.column_pad_short, 1);
	CHECK_INT((int)(app.mmap_threshold / (1024 * 1024)), 16);
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = app_new_tab(&app, "s");
	CHECK(doc != NULL);

	/* change settings and apply: immediate effect on live state */
	app.settings.word_wrap = 1;
	app.settings.line_numbers = 0;
	app.settings.tab_width = 8;
	app.settings.indent_width = 2;
	app.settings.indent_type = 1;
	app.settings.column_pad_short = 0;
	app.settings.mmap_threshold_mb = 1;
	app.settings.auto_indent = 0;
	app_apply_settings(&app);
	CHECK_INT(app.word_wrap, 1);
	CHECK_INT(app.show_line_numbers, 0);
	CHECK_INT(app.tab_width, 8);
	CHECK_INT(app.column_pad_short, 0);
	CHECK_INT((int)(app.mmap_threshold / (1024 * 1024)), 1);

	/* save and reload in a fresh app */
	CHECK_INT(app_save_settings(&app), 1);
	{
		App app2;
		CHECK(app_init(&app2, 1));
		app_load_settings(&app2);
		CHECK_INT(app2.settings.word_wrap, 1);
		CHECK_INT(app2.settings.line_numbers, 0);
		CHECK_INT(app2.settings.tab_width, 8);
		CHECK_INT(app2.settings.indent_width, 2);
		CHECK_INT(app2.settings.indent_type, 1);
		CHECK_INT(app2.settings.column_pad_short, 0);
		CHECK_INT(app2.settings.mmap_threshold_mb, 1);
		CHECK_INT(app2.settings.auto_indent, 0);
		CHECK_INT(app2.word_wrap, 1);
		CHECK_INT(app2.show_line_numbers, 0);
		CHECK_INT(app2.tab_width, 8);
		CHECK_INT(app2.column_pad_short, 0);
		app_shutdown(&app2);
	}

	/* auto indent off: Enter inserts a plain newline */
	app.settings.auto_indent = 0;
	app_apply_settings(&app);
	bridge_set_text(&doc->bridge, "  foo");
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 5 });
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	Rwindow_inject_key(app.window, R_KEY_ENTER, R_TRUE, 0);
	Rwindow_inject_key(app.window, R_KEY_ENTER, R_FALSE, 0);
	CHECK_STR(doc_text(&app), "  foo\n");
	bridge_undo(&doc->bridge);
	CHECK_STR(doc_text(&app), "  foo");
	/* auto indent on: Raven keeps the indentation of the line */
	app.settings.auto_indent = 1;
	app_apply_settings(&app);
	bridge_set_text(&doc->bridge, "  foo");
	bridge_set_language(&doc->bridge, "C");
	bridge_set_cursor(&doc->bridge, (EdPos){ 0, 5 });
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	Rwindow_inject_key(app.window, R_KEY_ENTER, R_TRUE, 0);
	Rwindow_inject_key(app.window, R_KEY_ENTER, R_FALSE, 0);
	CHECK_STR(doc_text(&app), "  foo\n  ");

	/* corrupt config falls back to defaults and reports a warning */
	CHECK(write_text(cfgpath, "broken line without equals\n", 26));
	{
		App app3;
		CHECK(app_init(&app3, 1));
		app_load_settings(&app3);
		CHECK_INT(app3.settings.indent_width, 4);
		CHECK_INT(app3.settings.word_wrap, 0);
		CHECK(strstr(app3.config_warnings, "corrupted") != NULL);
		CHECK(strstr(app3.message, "corrupted") != NULL || strstr(app3.config_warnings, "corrupted") != NULL);
		app_shutdown(&app3);
	}

	app_shutdown(&app);
	unsetenv("XDG_CONFIG_HOME");
	remove(cfgpath);
	rmdir(cfgdir);
	rmdir(dir);
}

static void test_fonts_and_theme(void) {
	App app;
	Document* doc;
	char path[1024];
	CHECK(app_init(&app, 1));
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = app_new_tab(&app, "f");
	CHECK(doc != NULL);
	/* built-in family names resolve without a file */
	CHECK_INT(app_resolve_font_path("DejaVu Sans", path, sizeof(path)), 1);
	CHECK(strstr(path, ".ttf") != NULL || strstr(path, ".otf") != NULL || strstr(path, ".ttc") != NULL);
	/* a direct path is accepted */
	CHECK_INT(app_resolve_font_path(path, path, sizeof(path)), 1);
	/* shell metacharacters are rejected */
	CHECK_INT(app_resolve_font_path("A';rm -rf /", path, sizeof(path)), 0);
	CHECK_INT(app_resolve_font_path("/no/such/font.ttf", path, sizeof(path)), 0);
	/* built-in fonts apply without errors */
	strcpy(app.settings.font_family, "Roboto");
	app.settings.font_size = 18;
	app_apply_settings(&app);
	CHECK_INT(app.font_load_failed, 0);
	CHECK_INT(app.active_font, Rfont_get_default());
	CHECK_INT(Rtheme_get_font(), Rfont_get_default());
	strcpy(app.settings.font_family, "Monospace");
	app_apply_settings(&app);
	CHECK_INT(app.font_load_failed, 0);
	CHECK_INT(app.active_font, Rfont_get_monospace());
	CHECK_INT(Rtheme_get_font(), Rfont_get_monospace());
	/* an unrelated setting change keeps the cached font */
	app.settings.word_wrap = !app.settings.word_wrap;
	app_apply_settings(&app);
	CHECK_INT(app.active_font, Rfont_get_monospace());
	CHECK_INT(Rtheme_get_font(), Rfont_get_monospace());
	/* changing the theme keeps the chosen font applied */
	app.settings.theme = 2;
	app_apply_settings(&app);
	CHECK_INT(Rtheme_get_font(), Rfont_get_monospace());
	/* clearing the font goes back to the look's own font */
	app.settings.font_family[0] = '\0';
	app_apply_settings(&app);
	CHECK_INT(app.active_font, R_INVALID_ID);
	CHECK_INT(app.custom_font, R_INVALID_ID);
	CHECK(Rtheme_get_font() != Rfont_get_monospace());
	/* nonexistent font file: falls back to the default and reports failure */
	strcpy(app.settings.font_family, "/no/such/font.ttf");
	app_apply_settings(&app);
	CHECK_INT(app.font_load_failed, 1);
	app.settings.font_family[0] = '\0';
	/* themes auto / light / dark apply without crashing */
	app.settings.theme = 0; app_apply_settings(&app);
	app.settings.theme = 1; app_apply_settings(&app);
	app.settings.theme = 2; app_apply_settings(&app);
	CHECK_INT(app_system_dark(), app_system_dark() ? 1 : 0);
	app_shutdown(&app);
}

static void test_no_completion(void) {
	App app;
	Document* doc;
	int i;
	CHECK(app_init(&app, 0)); /* timers active: completion must not be scheduled */
	CHECK(app_create_window(&app) != R_INVALID_ID);
	doc = app_new_tab(&app, "comp");
	bridge_set_language(&doc->bridge, "C");
	strcpy(doc->language, "C");
	bridge_set_text(&doc->bridge, "printf\n");
	bridge_set_cursor(&doc->bridge, (EdPos){ 1, 0 });
	app_apply_settings(&app);
	Rwidget_focus(doc->editor);
	Rdraw_frame();
	Rwindow_inject_text(app.window, "pri");
	CHECK_INT(Rtext_editor_is_completing(doc->editor), 0);
	for (i = 0; i < 30; i++) {
		Rwait_frame(0.02);
		CHECK_INT(Rtext_editor_is_completing(doc->editor), 0);
	}
	/* Ctrl+Space must not open the manual completion popup either */
	Rwindow_inject_key(app.window, R_KEY_SPACE, R_TRUE, R_MOD_CTRL);
	Rwindow_inject_key(app.window, R_KEY_SPACE, R_FALSE, R_MOD_CTRL);
	Rdraw_frame();
	CHECK_INT(Rtext_editor_is_completing(doc->editor), 0);
	CHECK_STR(Rtext_editor_get_text(doc->editor), "printf\npri");
	app_shutdown(&app);
}

static void test_example_config(void) {
#ifdef RAVEN_EDITOR_SOURCE_DIR
	Settings s;
	char path[1024];
	snprintf(path, sizeof(path), "%s/docs/config.example.ini", RAVEN_EDITOR_SOURCE_DIR);
	CHECK_INT(settings_load_file(&s, path), SETTINGS_LOAD_OK);
	CHECK_INT(s.warning_count, 0);
	CHECK_INT(s.theme, 0);
	CHECK_INT(s.ui_scale, 0);
	CHECK_INT(s.font_size, 13);
	CHECK_INT(s.language, 0);
	CHECK_INT(s.encoding, ENC_UTF8);
	CHECK_STR(s.font_family, "");
	CHECK_INT(keymap_chord_for(&s.keymap, "line.delete").key, R_KEY_K);
	CHECK_INT(keymap_chord_for(&s.keymap, "edit.find").mods, R_MOD_CTRL);
#endif
}

int main(void) {
	test_defaults();
	test_paths();
	test_roundtrip();
	test_missing_corrupt_partial();
	test_example_config();
	if (!test_init_raven()) {
		fprintf(stderr, "cannot start Raven headless\n");
		return 1;
	}
	test_app_settings();
	test_fonts_and_theme();
	test_no_completion();
	Rshutdown();
	return test_report("test_settings");
}
