/*
 * i18n.h - Chinese / English strings and language selection.
 *
 * The language comes from the [editor] language setting:
 *   auto (default): the system locale decides (Chinese locale -> zh, else en)
 *   zh:             Chinese
 *   en:             English
 * Every user-visible string of the application goes through i18n_get();
 * keymap.c (error details), settings.c (warnings) and the Raven find bar
 * (through Raven's own locale tables) are localised too.
 */
#ifndef RAVEN_EDITOR_I18N_H
#define RAVEN_EDITOR_I18N_H

#include <stddef.h>

typedef enum Lang {
	LANG_ZH = 0,
	LANG_EN = 1
} Lang;

typedef enum LangSetting {
	LANG_SETTING_AUTO = 0,
	LANG_SETTING_ZH = 1,
	LANG_SETTING_EN = 2
} LangSetting;

typedef enum StrId {
	/* application / status */
	STR_APP_TITLE = 0,
	STR_UNTITLED,
	STR_PLAIN_TEXT,
	STR_MIXED_EOL,
	STR_POSITION_FMT,
	STR_POSITION_COL_FMT,
	STR_READY,
	STR_NEW_TEXT,
	STR_OPENED_FMT,
	STR_CANNOT_READ_FMT,
	STR_OOM_READ_FMT,
	STR_OOM,
	STR_CANNOT_WRITE_FMT,
	STR_SAVED_FMT,
	STR_SAVE_DIALOG_TITLE,
	STR_OPEN_DIALOG_TITLE,
	STR_UNSAVED_TITLE,
	STR_UNSAVED_TEXT,
	STR_NO_COMMENT_SYNTAX,
	STR_LINE_NUMBERS_FMT,
	STR_WORD_WRAP_FMT,
	STR_ON,
	STR_OFF,
	STR_ABOUT_TITLE,
	STR_ABOUT_TEXT,
	STR_PLACEHOLDER,
	STR_CONFIG_CORRUPT_FMT,
	STR_CONFIG_PARTIAL_FMT,
	STR_FINDFILES_STATUS_FMT,
	STR_CANNOT_SCAN_FMT,
	STR_FINDFILES_RESULT_FMT,
	/* menus */
	STR_MENU_FILE,
	STR_MENU_EDIT,
	STR_MENU_VIEW,
	STR_MENU_HELP,
	STR_MENU_NEW,
	STR_MENU_OPEN,
	STR_MENU_SAVE,
	STR_MENU_SAVE_AS,
	STR_MENU_CLOSE_TAB,
	STR_MENU_QUIT,
	STR_MENU_UNDO,
	STR_MENU_REDO,
	STR_MENU_CUT,
	STR_MENU_COPY,
	STR_MENU_PASTE,
	STR_MENU_SELECT_ALL,
	STR_MENU_FIND,
	STR_MENU_REPLACE,
	STR_MENU_GOTO_LINE,
	STR_MENU_DELETE_LINE,
	STR_MENU_DUPLICATE_LINE,
	STR_MENU_MOVE_LINE_UP,
	STR_MENU_MOVE_LINE_DOWN,
	STR_MENU_DELETE_TO_EOL,
	STR_MENU_DELETE_TO_BOL,
	STR_MENU_TOGGLE_COMMENT,
	STR_MENU_FIND_IN_FILES,
	STR_MENU_SETTINGS,
	STR_MENU_LINE_NUMBERS,
	STR_MENU_WORD_WRAP,
	STR_MENU_SHOW_EOL,
	STR_MENU_NEXT_TAB,
	STR_MENU_PREV_TAB,
	STR_MENU_ABOUT,
	/* dialogs */
	STR_GOTO_LABEL,
	STR_CANCEL,
	STR_GO,
	STR_FINDFILES_TITLE,
	STR_FINDFILES_TEXT,
	STR_FINDFILES_FOLDER,
	STR_FINDFILES_FIND,
	STR_CLOSE,
	/* settings dialog */
	STR_SETTINGS_TITLE,
	STR_SETTING_LANGUAGE,
	STR_LANG_AUTO,
	STR_LANG_ZH,
	STR_LANG_EN,
	STR_SETTING_THEME,
	STR_THEME_LIGHT,
	STR_THEME_DARK,
	STR_SETTING_ENCODING,
	STR_ENCODING_UTF8,
	STR_ENCODING_GBK,
	STR_ENCODING_ANSI,
	STR_SETTING_INDENT_WIDTH,
	STR_SETTING_INDENT_TYPE,
	STR_INDENT_SPACES,
	STR_INDENT_TABS,
	STR_SETTING_TAB_WIDTH,
	STR_SETTING_AUTO_INDENT,
	STR_SETTING_WORD_WRAP,
	STR_SETTING_LINE_NUMBERS,
	STR_SETTING_INDENT_GUIDES,
	STR_SETTING_SHOW_EOL,
	STR_SETTING_COLUMN_PAD,
	STR_SETTING_MMAP,
	STR_SETTING_MIMALLOC_FMT,
	STR_SETTING_STRINGZILLA_FMT,
	STR_COMPILED_IN,
	STR_NOT_COMPILED_IN,
	STR_SETTING_SHORTCUTS_HINT,
	STR_SETTING_COLUMN_FIXED,
	STR_SETTING_EDITOR_RESERVED,
	STR_RESET_SHORTCUTS,
	STR_SETTINGS_DEFAULT_HINT,
	STR_SAVED_TO_FMT,
	STR_SAVED,
	STR_CANNOT_WRITE_CONFIG,
	STR_PRESS_KEYS,
	STR_PRESS_NEW_SHORTCUT,
	STR_REBIND_CANCELLED,
	STR_BOUND_TO_FMT,
	STR_CANNOT_BIND,
	STR_SHORTCUTS_RESET,
	STR_LANGUAGE_SAVED_RESTART,
	/* settings warnings */
	STR_WARN_CORRUPT_SECTION_FMT,
	STR_WARN_CORRUPT_KV_FMT,
	STR_WARN_CORRUPT_BINARY_FMT,
	STR_WARN_READ_FAIL_FMT,
	STR_WARN_TOO_LARGE_FMT,
	STR_WARN_OOM_FMT,
	STR_WARN_UNKNOWN_SECTION_FMT,
	STR_WARN_UNKNOWN_KEY_FMT,
	STR_WARN_INVALID_VALUE_FMT,
	STR_WARN_SHORTCUT_IGNORED_FMT,
	STR_WARN_CANNOT_PATH,
	/* keymap details */
	STR_ERR_UNKNOWN_ACTION_FMT,
	STR_ERR_FIXED_FMT,
	STR_ERR_PARSE_FMT,
	STR_ERR_RESERVED_FMT,
	STR_ERR_CONFLICT_FMT,
	STR_ERR_INVALID_KEY_FMT,
	/* encoding names */
	STR_ENC_UTF8,
	STR_ENC_GBK,
	STR_ENC_ANSI,
	STR_DISCARD,
	STR_X11_HINT,
	STR_SETTING_FONT,
	STR_FONT_DEFAULT,
	STR_FONT_MONOSPACE,
	STR_FONT_ROBOTO,
	STR_SETTING_FONT_SIZE,
	STR_FONT_LOAD_FAILED_FMT,
	STR_THEME_AUTO,
	STR_MENU_LINE_ACTIONS,
	STR_MENU_TOOLS,
	STR_SETTING_UI_SCALE,
	STR_SCALE_AUTO,
	STR_SETTING_WINDOW_MODE,
	STR_MODE_TABS,
	STR_MODE_SINGLE,
	STR_MODE_SINGLE_NEED_SAVE,
	STR_SETTING_REMEMBER_WINDOW,
	STR_SETTING_WINDOW_WIDTH,
	STR_SETTING_WINDOW_HEIGHT,
	STR_SETTING_RENDERER,
	STR_RENDERER_SOFTWARE,
	STR_RENDERER_VULKAN,
	STR_RENDERER_SAVED_RESTART,
	STR_RENDERER_FALLBACK,
	STR_COUNT
} StrId;

/* Text of a string in the given language (never NULL). */
const char* i18n_get(Lang lang, StrId id);
/* "中文" / "English" in the language itself. */
const char* i18n_lang_name(Lang lang);
/* Language code for Raven's locale ("zh" / "en"). */
const char* i18n_lang_code(Lang lang);

/* Pure locale detection: LC_ALL > LC_MESSAGES > LANGUAGE > LANG.
 * Chinese when the deciding value starts with "zh" (case-insensitive) or
 * its colon-separated LANGUAGE list contains a zh entry; everything else
 * (C, POSIX, empty, en_US...) is English. */
Lang i18n_detect_lang_env(const char* lc_all, const char* lc_messages, const char* lang, const char* language);
Lang i18n_detect_system_lang(void);
/* Resolves the language setting (auto/zh/en) with the given environment values. */
Lang i18n_resolve_lang(LangSetting setting, const char* lc_all, const char* lc_messages, const char* lang, const char* language);
/* Resolves a setting with the real process environment. */
Lang i18n_resolve_lang_env(LangSetting setting);
/* Setting name conversion for INI and the settings dialog. */
const char* i18n_lang_setting_name(LangSetting setting); /* "auto", "zh", "en" */
int i18n_lang_setting_from_string(const char* text, LangSetting* out);

/* Label of a keymap action in the given language, or NULL when unknown. */
const char* i18n_action_label(Lang lang, const char* action_id);

/* Installs Raven's own locale texts (find bar, etc.) and chooses the language. */
void i18n_apply_raven_locale(Lang lang);

#endif /* RAVEN_EDITOR_I18N_H */
