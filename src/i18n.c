/*
 * i18n.c - Chinese / English string table, locale detection, Raven locale glue.
 */
#include "i18n.h"

#include <Raven.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct I18nEntry {
	const char* zh;
	const char* en;
} I18nEntry;

static const I18nEntry g_strings[STR_COUNT] = {
	/* application / status */
	{ "Raven 编辑器", "Raven Editor" },                                              /* STR_APP_TITLE */
	{ "未命名", "Untitled" },                                                        /* STR_UNTITLED */
	{ "纯文本", "Plain text" },                                                      /* STR_PLAIN_TEXT */
	{ "混合 (CRLF/LF)", "Mixed (CRLF/LF)" },                                         /* STR_MIXED_EOL */
	{ "第 %d 行，第 %d 列", "Line %d, Column %d" },                                  /* STR_POSITION_FMT */
	{ "第 %d 行，第 %d 列  [列 %d:%d]", "Line %d, Column %d  [COL %d:%d]" },         /* STR_POSITION_COL_FMT */
	{ "就绪。Ctrl+O 打开文件。", "Ready. Ctrl+O opens a file." },                    /* STR_READY */
	{ "新建文本。", "New text." },                                                   /* STR_NEW_TEXT */
	{ "已打开 %s", "Opened %s" },                                                    /* STR_OPENED_FMT */
	{ "无法读取 %s", "Cannot read %s" },                                             /* STR_CANNOT_READ_FMT */
	{ "读取 %s 时内存不足", "Out of memory reading %s" },                            /* STR_OOM_READ_FMT */
	{ "内存不足", "Out of memory" },                                                 /* STR_OOM */
	{ "无法写入 %s", "Cannot write %s" },                                            /* STR_CANNOT_WRITE_FMT */
	{ "已保存 %s", "Saved %s" },                                                     /* STR_SAVED_FMT */
	{ "保存文件", "Save the text" },                                                 /* STR_SAVE_DIALOG_TITLE */
	{ "打开文件", "Open a text" },                                                   /* STR_OPEN_DIALOG_TITLE */
	{ "未保存的修改", "Unsaved changes" },                                           /* STR_UNSAVED_TITLE */
	{ "文本有未保存的修改，是否先保存？", "The text has changes that were not saved. Save them first?" }, /* STR_UNSAVED_TEXT */
	{ "当前文档没有注释语法", "No comment syntax for this document" },               /* STR_NO_COMMENT_SYNTAX */
	{ "行号：%s", "Line numbers: %s" },                                              /* STR_LINE_NUMBERS_FMT */
	{ "自动换行：%s", "Word wrap: %s" },                                             /* STR_WORD_WRAP_FMT */
	{ "开", "on" },                                                                  /* STR_ON */
	{ "关", "off" },                                                                 /* STR_OFF */
	{ "关于", "About" },                                                             /* STR_ABOUT_TITLE */
	{ "Raven Editor 0.1 —— 基于 Raven 0.3.1 的 C11 文本编辑器", "Raven Editor 0.1 - C11 text editor built on Raven 0.3.1" }, /* STR_ABOUT_TEXT */
	{ "在此输入，Ctrl+O 打开文件，或从文件管理器拖入文件。", "Type here, open a file (Ctrl+O), or drop one from the file manager." }, /* STR_PLACEHOLDER */
	{ "配置文件损坏，已加载默认设置。%s", "Configuration corrupted: defaults loaded. %s" }, /* STR_CONFIG_CORRUPT_FMT */
	{ "配置：部分条目被忽略。%s", "Configuration: some entries were ignored. %s" },  /* STR_CONFIG_PARTIAL_FMT */
	{ "在文件中查找：%lld 处匹配，分布于 %d/%d 个文件（%s）", "Find in files: %lld matches in %d of %d files (%s)" }, /* STR_FINDFILES_STATUS_FMT */
	{ "无法扫描 %s", "Cannot scan %s" },                                             /* STR_CANNOT_SCAN_FMT */
	{ "%lld 处匹配，分布于 %d/%d 个文件", "%lld matches in %d of %d files" },        /* STR_FINDFILES_RESULT_FMT */
	/* menus */
	{ "文件", "File" },                                                              /* STR_MENU_FILE */
	{ "编辑", "Edit" },                                                              /* STR_MENU_EDIT */
	{ "视图", "View" },                                                              /* STR_MENU_VIEW */
	{ "帮助", "Help" },                                                              /* STR_MENU_HELP */
	{ "新建", "New" },                                                               /* STR_MENU_NEW */
	{ "打开...", "Open..." },                                                        /* STR_MENU_OPEN */
	{ "保存", "Save" },                                                              /* STR_MENU_SAVE */
	{ "另存为...", "Save As..." },                                                   /* STR_MENU_SAVE_AS */
	{ "关闭标签", "Close Tab" },                                                     /* STR_MENU_CLOSE_TAB */
	{ "退出", "Quit" },                                                              /* STR_MENU_QUIT */
	{ "撤销", "Undo" },                                                              /* STR_MENU_UNDO */
	{ "重做", "Redo" },                                                              /* STR_MENU_REDO */
	{ "剪切", "Cut" },                                                               /* STR_MENU_CUT */
	{ "复制", "Copy" },                                                              /* STR_MENU_COPY */
	{ "粘贴", "Paste" },                                                             /* STR_MENU_PASTE */
	{ "全选", "Select All" },                                                        /* STR_MENU_SELECT_ALL */
	{ "查找...", "Find..." },                                                        /* STR_MENU_FIND */
	{ "替换...", "Replace..." },                                                     /* STR_MENU_REPLACE */
	{ "跳转行...", "Go to Line..." },                                                /* STR_MENU_GOTO_LINE */
	{ "删除行", "Delete Line" },                                                     /* STR_MENU_DELETE_LINE */
	{ "复制行", "Duplicate Line" },                                                  /* STR_MENU_DUPLICATE_LINE */
	{ "上移行", "Move Line Up" },                                                    /* STR_MENU_MOVE_LINE_UP */
	{ "下移行", "Move Line Down" },                                                  /* STR_MENU_MOVE_LINE_DOWN */
	{ "删除到行尾", "Delete to Line End" },                                          /* STR_MENU_DELETE_TO_EOL */
	{ "删除到行首", "Delete to Line Start" },                                        /* STR_MENU_DELETE_TO_BOL */
	{ "切换注释", "Toggle Comment" },                                                /* STR_MENU_TOGGLE_COMMENT */
	{ "在文件中查找...", "Find in Files..." },                                       /* STR_MENU_FIND_IN_FILES */
	{ "设置...", "Settings..." },                                                    /* STR_MENU_SETTINGS */
	{ "行号", "Line numbers" },                                                      /* STR_MENU_LINE_NUMBERS */
	{ "自动换行", "Word wrap" },                                                     /* STR_MENU_WORD_WRAP */
	{ "显示行尾符", "Show line endings" },                                           /* STR_MENU_SHOW_EOL */
	{ "下一标签", "Next tab" },                                                      /* STR_MENU_NEXT_TAB */
	{ "上一标签", "Previous tab" },                                                  /* STR_MENU_PREV_TAB */
	{ "关于", "About" },                                                             /* STR_MENU_ABOUT */
	/* dialogs */
	{ "行号：", "Line number:" },                                                    /* STR_GOTO_LABEL */
	{ "取消", "Cancel" },                                                            /* STR_CANCEL */
	{ "跳转", "Go" },                                                                /* STR_GO */
	{ "在文件中查找（预扫描；编辑器内查找为 Ctrl+F）", "Find in files (pre-scan; the editor's own find is Ctrl+F)" }, /* STR_FINDFILES_TITLE */
	{ "文本：", "Text:" },                                                           /* STR_FINDFILES_TEXT */
	{ "目录：", "Folder:" },                                                         /* STR_FINDFILES_FOLDER */
	{ "查找", "Find" },                                                              /* STR_FINDFILES_FIND */
	{ "关闭", "Close" },                                                             /* STR_CLOSE */
	/* settings dialog */
	{ "设置", "Settings" },                                                          /* STR_SETTINGS_TITLE */
	{ "语言（重启后生效）", "Language (restart to apply)" },                         /* STR_SETTING_LANGUAGE */
	{ "跟随系统", "Follow system" },                                                 /* STR_LANG_AUTO */
	{ "中文", "中文" },                                                              /* STR_LANG_ZH */
	{ "英文", "English" },                                                           /* STR_LANG_EN */
	{ "主题", "Theme" },                                                             /* STR_SETTING_THEME */
	{ "亮色", "Light" },                                                             /* STR_THEME_LIGHT */
	{ "暗色", "Dark" },                                                              /* STR_THEME_DARK */
	{ "文件编码", "File encoding" },                                                 /* STR_SETTING_ENCODING */
	{ "UTF-8（默认）", "UTF-8 (default)" },                                          /* STR_ENCODING_UTF8 */
	{ "GBK", "GBK" },                                                                /* STR_ENCODING_GBK */
	{ "ANSI（兜底）", "ANSI (fallback)" },                                           /* STR_ENCODING_ANSI */
	{ "缩进宽度（1-16）", "Indent width (1-16)" },                                   /* STR_SETTING_INDENT_WIDTH */
	{ "缩进类型", "Indent type" },                                                   /* STR_SETTING_INDENT_TYPE */
	{ "空格", "Spaces" },                                                            /* STR_INDENT_SPACES */
	{ "制表符", "Tabs" },                                                            /* STR_INDENT_TABS */
	{ "Tab 宽度（1-16）", "Tab width (1-16)" },                                      /* STR_SETTING_TAB_WIDTH */
	{ "自动缩进", "Auto indent" },                                                   /* STR_SETTING_AUTO_INDENT */
	{ "自动换行", "Word wrap" },                                                     /* STR_SETTING_WORD_WRAP */
	{ "行号", "Line numbers" },                                                      /* STR_SETTING_LINE_NUMBERS */
	{ "缩进参考线（Raven 中无视觉效果）", "Indent guides (no visual effect in Raven)" }, /* STR_SETTING_INDENT_GUIDES */
	{ "显示行尾符", "Show line endings" },                                           /* STR_SETTING_SHOW_EOL */
	{ "列模式短行补空格", "Pad short lines in column mode" },                        /* STR_SETTING_COLUMN_PAD */
	{ "mmap 阈值（MB，0=关闭）", "mmap threshold (MB, 0=off)" },                     /* STR_SETTING_MMAP */
	{ "mimalloc（%s）", "mimalloc (%s)" },                                           /* STR_SETTING_MIMALLOC_FMT */
	{ "StringZilla（%s）", "StringZilla (%s)" },                                     /* STR_SETTING_STRINGZILLA_FMT */
	{ "已编译", "compiled in" },                                                     /* STR_COMPILED_IN */
	{ "未编译", "not compiled in" },                                                 /* STR_NOT_COMPILED_IN */
	{ "快捷键（点击按钮后按下新按键，Esc 取消）", "Shortcuts (click a button, then press the new keys; Esc cancels)" }, /* STR_SETTING_SHORTCUTS_HINT */
	{ "列模式（固定手势）：Alt+左键拖拽选择，Shift+Alt+方向键扩展，Esc 退出，Ctrl+C/X/V 矩形剪贴板。", "Column mode (fixed gestures): Alt+Left drag select, Shift+Alt+Arrows extend, Esc exit, Ctrl+C/X/V rectangle clipboard." }, /* STR_SETTING_COLUMN_FIXED */
	{ "编辑器保留键（Raven 优先处理）：Ctrl+C/X/V/A/Z/Y/F/H/G/D/斜杠/空格、F3、Ctrl+Shift+L、Ctrl+Alt+Up/Down。", "Editor-reserved keys (Raven handles them first): Ctrl+C/X/V/A/Z/Y/F/H/G/D/Slash/Space, F3, Ctrl+Shift+L, Ctrl+Alt+Up/Down." }, /* STR_SETTING_EDITOR_RESERVED */
	{ "重置快捷键", "Reset shortcuts" },                                             /* STR_RESET_SHORTCUTS */
	{ "修改即时生效并保存到配置文件", "Changes apply immediately and are saved to the config file" }, /* STR_SETTINGS_DEFAULT_HINT */
	{ "已保存到 %s", "Saved to %s" },                                                /* STR_SAVED_TO_FMT */
	{ "已保存", "Saved" },                                                           /* STR_SAVED */
	{ "无法写入配置文件", "Cannot write the configuration file" },                   /* STR_CANNOT_WRITE_CONFIG */
	{ "请按键...", "Press keys..." },                                                /* STR_PRESS_KEYS */
	{ "按下新的快捷键（Esc 取消）", "Press the new shortcut (Esc cancels)" },        /* STR_PRESS_NEW_SHORTCUT */
	{ "已取消重绑", "Rebind cancelled" },                                            /* STR_REBIND_CANCELLED */
	{ "已将 %s 绑定为 %s", "Bound %s to %s" },                                       /* STR_BOUND_TO_FMT */
	{ "无法绑定该快捷键", "Cannot bind this shortcut" },                             /* STR_CANNOT_BIND */
	{ "快捷键已重置为默认", "Shortcuts reset to defaults" },                         /* STR_SHORTCUTS_RESET */
	{ "语言已保存，重启编辑器后生效", "Language saved; restart the editor to apply" }, /* STR_LANGUAGE_SAVED_RESTART */
	/* settings warnings */
	{ "配置文件已损坏（第 %d 行：节头无效），已回退默认设置", "config corrupted at line %d: bad section header; defaults used" }, /* STR_WARN_CORRUPT_SECTION_FMT */
	{ "配置文件已损坏（第 %d 行：缺少 key=value），已回退默认设置", "config corrupted at line %d: expected key=value; defaults used" }, /* STR_WARN_CORRUPT_KV_FMT */
	{ "配置文件已损坏（包含二进制数据）：%s", "config file is corrupted (binary data): %s" }, /* STR_WARN_CORRUPT_BINARY_FMT */
	{ "无法读取配置文件：%s", "cannot read config file: %s" },                        /* STR_WARN_READ_FAIL_FMT */
	{ "配置文件过大或无法读取：%s", "config file is too large or unreadable: %s" },  /* STR_WARN_TOO_LARGE_FMT */
	{ "读取 %s 时内存不足", "out of memory reading %s" },                            /* STR_WARN_OOM_FMT */
	{ "第 %d 行：未知节 [%s] 已忽略", "line %d: unknown section [%s] ignored" },     /* STR_WARN_UNKNOWN_SECTION_FMT */
	{ "第 %d 行：未知设置项 \"%s\" 已忽略", "line %d: unknown setting \"%s\" ignored" }, /* STR_WARN_UNKNOWN_KEY_FMT */
	{ "第 %d 行：%s 的值 \"%s\" 无效，保留默认值", "line %d: %s: invalid value \"%s\"; default kept" }, /* STR_WARN_INVALID_VALUE_FMT */
	{ "第 %d 行：快捷键条目被忽略：%s", "line %d: shortcut entry ignored: %s" },      /* STR_WARN_SHORTCUT_IGNORED_FMT */
	{ "无法确定配置路径，使用默认设置", "cannot determine the config path; defaults used" }, /* STR_WARN_CANNOT_PATH */
	/* keymap details */
	{ "未知动作“%s”", "unknown action \"%s\"" },                                     /* STR_ERR_UNKNOWN_ACTION_FMT */
	{ "动作“%s”为固定项，不可重绑", "action \"%s\" is fixed and cannot be rebound" }, /* STR_ERR_FIXED_FMT */
	{ "无法解析 %s 的快捷键“%s”", "cannot parse shortcut for %s: \"%s\"" },          /* STR_ERR_PARSE_FMT */
	{ "%s：“%s”是系统保留快捷键", "%s: \"%s\" is reserved by the system" },          /* STR_ERR_RESERVED_FMT */
	{ "%s：“%s”与 %s 冲突", "%s: \"%s\" conflicts with %s" },                        /* STR_ERR_CONFLICT_FMT */
	{ "%s：“%s”包含无效按键", "%s: invalid key in \"%s\"" },                         /* STR_ERR_INVALID_KEY_FMT */
	/* encoding names */
	{ "UTF-8", "UTF-8" },                                                            /* STR_ENC_UTF8 */
	{ "GBK", "GBK" },                                                                /* STR_ENC_GBK */
	{ "ANSI", "ANSI" },                                                              /* STR_ENC_ANSI */
	{ "不保存", "Discard" },                                                         /* STR_DISCARD */
	{ "无法连接图形显示（X11）。请确认已设置 DISPLAY（如 DISPLAY=:0）并在图形桌面中运行；无图形环境可使用 RAVEN_BACKEND=null。",
	  "Cannot connect to the X11 display. Set DISPLAY (e.g. DISPLAY=:0) and run from a graphical session; for headless use RAVEN_BACKEND=null." }, /* STR_X11_HINT */
	{ "字体", "Font" },                                                             /* STR_SETTING_FONT */
	{ "默认（跟随主题）", "Default (theme)" },                                       /* STR_FONT_DEFAULT */
	{ "等宽（内置）", "Monospace (built-in)" },                                      /* STR_FONT_MONOSPACE */
	{ "Roboto（内置）", "Roboto (built-in)" },                                       /* STR_FONT_ROBOTO */
	{ "字体大小（6-48）", "Font size (6-48)" },                                      /* STR_SETTING_FONT_SIZE */
	{ "无法加载字体 %s，已使用默认字体", "Cannot load font %s, using the default font" }, /* STR_FONT_LOAD_FAILED_FMT */
	{ "跟随系统", "Follow system" },                                                 /* STR_THEME_AUTO */
	{ "行操作", "Line Actions" },                                                    /* STR_MENU_LINE_ACTIONS */
	{ "工具", "Tools" },                                                             /* STR_MENU_TOOLS */
	{ "界面缩放（系统 DPI 之上）", "UI scale (on top of system DPI)" },              /* STR_SETTING_UI_SCALE */
	{ "自动", "Auto" },                                                              /* STR_SCALE_AUTO */
	{ "窗口模式", "Window mode" },                                                   /* STR_SETTING_WINDOW_MODE */
	{ "多标签页", "Tabs" },                                                          /* STR_MODE_TABS */
	{ "单窗口", "Single window" },                                                   /* STR_MODE_SINGLE */
	{ "切换到单窗口模式前，请先保存或关闭其它标签", "Save or close the other tabs before switching to single-window mode" }, /* STR_MODE_SINGLE_NEED_SAVE */
	{ "下一次打开保留窗口大小", "Remember window size" },              /* STR_SETTING_REMEMBER_WINDOW */
	{ "窗口宽度", "Window width" },                                                   /* STR_SETTING_WINDOW_WIDTH */
	{ "窗口高度", "Window height" },                                                  /* STR_SETTING_WINDOW_HEIGHT */
	{ "渲染后端（重启生效）", "Renderer (restart to apply)" },                        /* STR_SETTING_RENDERER */
	{ "软件渲染（CPU）", "Software (CPU)" },                                         /* STR_RENDERER_SOFTWARE */
	{ "Vulkan（GPU）", "Vulkan (GPU)" },                                             /* STR_RENDERER_VULKAN */
	{ "渲染后端将在重启后生效", "The renderer will change after restart" },          /* STR_RENDERER_SAVED_RESTART */
	{ "Vulkan 初始化失败，已回退到软件渲染", "Vulkan initialization failed; using software rendering" } /* STR_RENDERER_FALLBACK */
};

typedef char i18n_table_size_check[(sizeof(g_strings) / sizeof(g_strings[0]) == STR_COUNT) ? 1 : -1];

const char* i18n_get(Lang lang, StrId id) {
	if ((int)id < 0 || id >= STR_COUNT) return "";
	return lang == LANG_ZH ? g_strings[id].zh : g_strings[id].en;
}

const char* i18n_lang_name(Lang lang) {
	return lang == LANG_ZH ? "中文" : "English";
}

const char* i18n_lang_code(Lang lang) {
	return lang == LANG_ZH ? "zh" : "en";
}

static int starts_with_zh(const char* value) {
	if (!value) return 0;
	while (*value == ' ' || *value == '\t') value++;
	return (value[0] == 'z' || value[0] == 'Z') && (value[1] == 'h' || value[1] == 'H');
}

static int list_has_zh(const char* list) {
	const char* p = list;
	if (!list) return 0;
	while (*p) {
		const char* colon = strchr(p, ':');
		size_t len = colon ? (size_t)(colon - p) : strlen(p);
		if (len >= 2 && (p[0] == 'z' || p[0] == 'Z') && (p[1] == 'h' || p[1] == 'H')) return 1;
		if (!colon) break;
		p = colon + 1;
	}
	return 0;
}

Lang i18n_detect_lang_env(const char* lc_all, const char* lc_messages, const char* lang, const char* language) {
	if (lc_all && lc_all[0]) return starts_with_zh(lc_all) ? LANG_ZH : LANG_EN;
	if (lc_messages && lc_messages[0]) {
		if (starts_with_zh(lc_messages)) return LANG_ZH;
		if (strcmp(lc_messages, "C") == 0 || strcmp(lc_messages, "POSIX") == 0) return LANG_EN;
		return LANG_EN;
	}
	if (language && language[0]) return list_has_zh(language) ? LANG_ZH : LANG_EN;
	if (lang && lang[0]) return starts_with_zh(lang) ? LANG_ZH : LANG_EN;
	return LANG_EN;
}

Lang i18n_detect_system_lang(void) {
	return i18n_detect_lang_env(getenv("LC_ALL"), getenv("LC_MESSAGES"), getenv("LANG"), getenv("LANGUAGE"));
}

Lang i18n_resolve_lang(LangSetting setting, const char* lc_all, const char* lc_messages, const char* lang, const char* language) {
	if (setting == LANG_SETTING_ZH) return LANG_ZH;
	if (setting == LANG_SETTING_EN) return LANG_EN;
	return i18n_detect_lang_env(lc_all, lc_messages, lang, language);
}

Lang i18n_resolve_lang_env(LangSetting setting) {
	return i18n_resolve_lang(setting, getenv("LC_ALL"), getenv("LC_MESSAGES"), getenv("LANG"), getenv("LANGUAGE"));
}

const char* i18n_lang_setting_name(LangSetting setting) {
	switch (setting) {
		case LANG_SETTING_ZH: return "zh";
		case LANG_SETTING_EN: return "en";
		default: return "auto";
	}
}

int i18n_lang_setting_from_string(const char* text, LangSetting* out) {
	if (!text || !out) return 0;
	if (strcmp(text, "auto") == 0) { *out = LANG_SETTING_AUTO; return 1; }
	if (strcmp(text, "zh") == 0) { *out = LANG_SETTING_ZH; return 1; }
	if (strcmp(text, "en") == 0) { *out = LANG_SETTING_EN; return 1; }
	return 0;
}

/* ---------------------------------------------------------------------------
 *  Keymap action labels
 * ------------------------------------------------------------------------- */

typedef struct ActionLabel {
	const char* id;
	const char* zh;
	const char* en;
} ActionLabel;

static const ActionLabel g_action_labels[] = {
	{ "file.new", "新建文件", "New file" },
	{ "file.open", "打开文件...", "Open file..." },
	{ "file.save", "保存", "Save" },
	{ "file.save_as", "另存为...", "Save as..." },
	{ "file.close", "关闭标签", "Close tab" },
	{ "file.quit", "退出", "Quit" },
	{ "edit.undo", "撤销", "Undo" },
	{ "edit.redo", "重做", "Redo" },
	{ "edit.cut", "剪切", "Cut" },
	{ "edit.copy", "复制", "Copy" },
	{ "edit.paste", "粘贴", "Paste" },
	{ "edit.select_all", "全选", "Select all" },
	{ "line.delete", "删除行", "Delete line" },
	{ "line.duplicate", "复制行", "Duplicate line" },
	{ "line.move_up", "上移行", "Move line up" },
	{ "line.move_down", "下移行", "Move line down" },
	{ "line.delete_to_eol", "删除到行尾", "Delete to line end" },
	{ "line.delete_to_bol", "删除到行首", "Delete to line start" },
	{ "line.toggle_comment", "切换注释", "Toggle comment" },
	{ "edit.find", "查找...", "Find..." },
	{ "edit.replace", "替换...", "Replace..." },
	{ "edit.goto_line", "跳转行...", "Go to line..." },
	{ "view.next_tab", "下一标签", "Next tab" },
	{ "view.prev_tab", "上一标签", "Previous tab" },
	{ "column.drag", "列选择（Alt+左键拖拽）", "Column select (Alt+Left drag)" },
	{ "column.extend", "扩展列（Shift+Alt+方向键）", "Extend column (Shift+Alt+Arrows)" },
	{ "column.exit", "退出列模式（Esc）", "Exit column mode (Esc)" },
	{ "column.clipboard", "列复制/剪切/粘贴（Ctrl+C/X/V）", "Column copy/cut/paste (Ctrl+C/X/V)" }
};

const char* i18n_action_label(Lang lang, const char* action_id) {
	size_t i;
	if (!action_id) return NULL;
	for (i = 0; i < sizeof(g_action_labels) / sizeof(g_action_labels[0]); i++) {
		if (strcmp(g_action_labels[i].id, action_id) == 0)
			return lang == LANG_ZH ? g_action_labels[i].zh : g_action_labels[i].en;
	}
	return NULL;
}

/* ---------------------------------------------------------------------------
 *  Raven's own built-in strings (find bar, combo box, ...)
 * ------------------------------------------------------------------------- */

typedef struct RavenText {
	const char* key;
	const char* zh;
	const char* en;
} RavenText;

static const RavenText g_raven_texts[] = {
	{ "Raven.Find", "查找", "Find" },
	{ "Raven.Replace", "替换", "Replace" },
	{ "Raven.ReplaceAll", "全部替换", "Replace all" },
	{ "Raven.FindNoResults", "无匹配结果", "No results" },
	{ "Raven.FindCount", "第 {0} 个，共 {1} 个", "{0} of {1}" },
	{ "Raven.FindMatchCase", "区分大小写", "Match case" },
	{ "Raven.FindWholeWord", "全词匹配", "Whole word" },
	{ "Raven.FindPrevious", "上一个匹配 (Shift+Enter)", "Previous match (Shift+Enter)" },
	{ "Raven.FindNext", "下一个匹配 (Enter)", "Next match (Enter)" },
	{ "Raven.FindClose", "关闭 (Escape)", "Close (Escape)" },
	{ "Raven.FindToggleReplace", "切换替换", "Toggle replace" },
	{ "Raven.FindRegex", "正则表达式", "Regular expression" },
	{ "Raven.FindNotValid", "无效", "Not valid" },
	{ "Raven.NoMatches", "无匹配项", "No matches" }
};

void i18n_apply_raven_locale(Lang lang) {
	size_t i;
	if (!Ris_initialized()) return;
	for (i = 0; i < sizeof(g_raven_texts) / sizeof(g_raven_texts[0]); i++) {
		Rlocale_set_text("zh", g_raven_texts[i].key, g_raven_texts[i].zh);
		Rlocale_set_text("en", g_raven_texts[i].key, g_raven_texts[i].en);
	}
	Rlocale_set_fallback_language("en");
	Rlocale_set_language(i18n_lang_code(lang));
}
