/* i18n tests: string table completeness, locale detection, action labels, Raven locale, app language. */
#include "test_util.h"
#include "i18n.h"
#include "app.h"
#include "keymap.h"

#include <unistd.h>
#include <sys/stat.h>

static void test_table_complete(void) {
	int i;
	for (i = 0; i < STR_COUNT; i++) {
		const char* zh = i18n_get(LANG_ZH, (StrId)i);
		const char* en = i18n_get(LANG_EN, (StrId)i);
		CHECK(zh != NULL && zh[0] != '\0');
		CHECK(en != NULL && en[0] != '\0');
	}
	CHECK_STR(i18n_get(LANG_ZH, STR_MENU_FILE), "文件");
	CHECK_STR(i18n_get(LANG_EN, STR_MENU_FILE), "File");
	CHECK_STR(i18n_get(LANG_ZH, STR_READY), "就绪。Ctrl+O 打开文件。");
	CHECK_STR(i18n_get(LANG_ZH, STR_UNTITLED), "未命名");
	CHECK_STR(i18n_get(LANG_ZH, STR_MENU_SETTINGS), "设置...");
	CHECK_STR(i18n_get(LANG_EN, STR_MENU_SETTINGS), "Settings...");
	CHECK_STR(i18n_get(LANG_ZH, STR_THEME_LIGHT), "亮色");
	CHECK_STR(i18n_get(LANG_EN, STR_THEME_DARK), "Dark");
	CHECK_STR(i18n_get(LANG_ZH, STR_ENC_UTF8), "UTF-8");
	/* format strings keep their placeholders in both languages */
	CHECK(strstr(i18n_get(LANG_ZH, STR_CONFIG_CORRUPT_FMT), "%s") != NULL);
	CHECK(strstr(i18n_get(LANG_EN, STR_CONFIG_CORRUPT_FMT), "%s") != NULL);
	CHECK(strstr(i18n_get(LANG_ZH, STR_POSITION_COL_FMT), "%d:%d") != NULL);
	CHECK(strstr(i18n_get(LANG_EN, STR_POSITION_COL_FMT), "%d:%d") != NULL);
}

static void test_detection(void) {
	/* pure environment detection */
	CHECK_INT(i18n_detect_lang_env(NULL, NULL, "zh_CN.UTF-8", NULL), LANG_ZH);
	CHECK_INT(i18n_detect_lang_env(NULL, NULL, "zh_TW.UTF-8", NULL), LANG_ZH);
	CHECK_INT(i18n_detect_lang_env(NULL, NULL, "ZH_cn", NULL), LANG_ZH);
	CHECK_INT(i18n_detect_lang_env(NULL, NULL, "en_US.UTF-8", NULL), LANG_EN);
	CHECK_INT(i18n_detect_lang_env(NULL, NULL, "C", NULL), LANG_EN);
	CHECK_INT(i18n_detect_lang_env(NULL, NULL, "POSIX", NULL), LANG_EN);
	CHECK_INT(i18n_detect_lang_env(NULL, NULL, "", NULL), LANG_EN);
	CHECK_INT(i18n_detect_lang_env(NULL, NULL, NULL, NULL), LANG_EN);
	/* precedence: LC_ALL > LC_MESSAGES > LANGUAGE > LANG */
	CHECK_INT(i18n_detect_lang_env("zh_CN.UTF-8", "en_US.UTF-8", "en_US.UTF-8", "en"), LANG_ZH);
	CHECK_INT(i18n_detect_lang_env("en_US.UTF-8", "zh_CN.UTF-8", "zh_CN.UTF-8", "zh"), LANG_EN);
	CHECK_INT(i18n_detect_lang_env(NULL, "zh_CN.UTF-8", "en_US.UTF-8", "en"), LANG_ZH);
	CHECK_INT(i18n_detect_lang_env(NULL, NULL, "en_US.UTF-8", "zh_CN:en_US"), LANG_ZH);
	CHECK_INT(i18n_detect_lang_env(NULL, NULL, "en_US.UTF-8", "fr_FR:en_US"), LANG_EN);
	/* explicit settings override the environment */
	CHECK_INT(i18n_resolve_lang(LANG_SETTING_AUTO, NULL, NULL, "zh_CN.UTF-8", NULL), LANG_ZH);
	CHECK_INT(i18n_resolve_lang(LANG_SETTING_AUTO, NULL, NULL, "en_US.UTF-8", NULL), LANG_EN);
	CHECK_INT(i18n_resolve_lang(LANG_SETTING_ZH, NULL, NULL, "en_US.UTF-8", NULL), LANG_ZH);
	CHECK_INT(i18n_resolve_lang(LANG_SETTING_EN, NULL, NULL, "zh_CN.UTF-8", NULL), LANG_EN);
	/* setting names roundtrip */
	{
		LangSetting setting = LANG_SETTING_AUTO;
		CHECK_STR(i18n_lang_setting_name(LANG_SETTING_AUTO), "auto");
		CHECK_STR(i18n_lang_setting_name(LANG_SETTING_ZH), "zh");
		CHECK_STR(i18n_lang_setting_name(LANG_SETTING_EN), "en");
		CHECK_INT(i18n_lang_setting_from_string("zh", &setting), 1);
		CHECK_INT(setting, LANG_SETTING_ZH);
		CHECK_INT(i18n_lang_setting_from_string("en", &setting), 1);
		CHECK_INT(setting, LANG_SETTING_EN);
		CHECK_INT(i18n_lang_setting_from_string("auto", &setting), 1);
		CHECK_INT(setting, LANG_SETTING_AUTO);
		CHECK_INT(i18n_lang_setting_from_string("fr", &setting), 0);
	}
}

static void test_action_labels(void) {
	int i, count = keymap_action_count();
	for (i = 0; i < count; i++) {
		const char* id = keymap_action_id(i);
		const char* zh = i18n_action_label(LANG_ZH, id);
		const char* en = i18n_action_label(LANG_EN, id);
		CHECK(zh != NULL && zh[0] != '\0');
		CHECK(en != NULL && en[0] != '\0');
	}
	CHECK(i18n_action_label(LANG_EN, "no.such.action") == NULL);
	CHECK_STR(i18n_action_label(LANG_ZH, "line.delete"), "删除行");
	CHECK_STR(i18n_action_label(LANG_EN, "line.delete"), "Delete line");
}

static void test_raven_locale(void) {
	CHECK_INT(i18n_detect_lang_env(NULL, NULL, "C", NULL), LANG_EN);
	i18n_apply_raven_locale(LANG_ZH);
	CHECK_STR(Rtr("Raven.Find"), "查找");
	CHECK_STR(Rtr("Raven.Replace"), "替换");
	CHECK_STR(Rtr("Raven.NoMatches"), "无匹配项");
	i18n_apply_raven_locale(LANG_EN);
	CHECK_STR(Rtr("Raven.Find"), "Find");
	CHECK_STR(Rtr("Raven.Replace"), "Replace");
	CHECK_STR(Rtr("Raven.NoMatches"), "No matches");
	i18n_apply_raven_locale(LANG_ZH);
	CHECK_STR(Rtr("Raven.Find"), "查找");
}

static void write_cfg(const char* dir, const char* text) {
	char path[512];
	FILE* f;
	snprintf(path, sizeof(path), "%s/raven-editor/config.ini", dir);
	{
		char cmd[600];
		snprintf(cmd, sizeof(cmd), "mkdir -p '%s/raven-editor'", dir);
		(void)!system(cmd);
	}
	f = fopen(path, "wb");
	if (f) {
		fputs(text, f);
		fclose(f);
	}
}

static void test_app_language(void) {
	App app;
	char dir[256];
	snprintf(dir, sizeof(dir), "/tmp/raven-editor-i18n-%ld", (long)getpid());
	setenv("XDG_CONFIG_HOME", dir, 1);
	unsetenv("LC_ALL");
	unsetenv("LC_MESSAGES");
	unsetenv("LANGUAGE");
	setenv("LANG", "zh_CN.UTF-8", 1);
	/* app_init alone resolves auto from the environment */
	CHECK(app_init(&app, 1));
	CHECK_INT(app.lang, LANG_ZH);
	app_shutdown(&app);
	setenv("LANG", "en_US.UTF-8", 1);
	CHECK(app_init(&app, 1));
	CHECK_INT(app.lang, LANG_EN);
	app_shutdown(&app);

	/* config language=en overrides a Chinese environment */
	write_cfg(dir, "[editor]\nlanguage=en\n");
	setenv("LANG", "zh_CN.UTF-8", 1);
	CHECK(app_init(&app, 1));
	app_load_settings(&app);
	CHECK_INT(app.lang, LANG_EN);
	CHECK_INT(app.config_load_result, SETTINGS_LOAD_OK);
	app_shutdown(&app);

	/* config language=zh overrides an English environment */
	write_cfg(dir, "[editor]\nlanguage=zh\n");
	setenv("LANG", "C", 1);
	CHECK(app_init(&app, 1));
	app_load_settings(&app);
	CHECK_INT(app.lang, LANG_ZH);
	app_shutdown(&app);

	/* partial config warnings are formatted in the resolved language */
	write_cfg(dir, "[editor]\nlanguage=zh\nindent_width=999\n");
	setenv("LANG", "C", 1);
	CHECK(app_init(&app, 1));
	app_load_settings(&app);
	CHECK_INT(app.lang, LANG_ZH);
	CHECK_INT(app.config_load_result, SETTINGS_LOAD_PARTIAL);
	CHECK(strstr(app.config_warnings, "无效") != NULL);
	app_shutdown(&app);

	/* theme/encoding defaults and English warnings */
	{
		char cmd[400];
		snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir);
		(void)!system(cmd);
	}
	unsetenv("XDG_CONFIG_HOME");
	setenv("LANG", "C", 1);
}

int main(void) {
	test_table_complete();
	test_detection();
	test_action_labels();
	if (!test_init_raven()) {
		fprintf(stderr, "cannot start Raven headless\n");
		return 1;
	}
	test_raven_locale();
	test_app_language();
	Rshutdown();
	return test_report("test_i18n");
}
