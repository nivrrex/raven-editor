#ifndef RAVEN_EDITOR_UI_H
#define RAVEN_EDITOR_UI_H

#include "app.h"

/* Builds the main window (menus, tab view, status bar) and stores widget ids in App. */
Rid ui_build(App* app);
/* Opens the "Go to line" dialog for the active document. */
void ui_open_goto_dialog(App* app);
/* Syncs checkable menu items with the App view toggles. */
void ui_sync_view_menu(App* app);
/* Opens the settings dialog (stage 6). */
void ui_open_settings_dialog(App* app);
/* Opens the Find in Files dialog (stage 7). */
void ui_open_find_files_dialog(App* app);
/* Modal prompt for unsaved changes: 2 = save, 1 = discard, 0 = cancel. */
int ui_ask_unsaved(App* app);
/* Modal About dialog. */
void ui_open_about_dialog(App* app);

#endif /* RAVEN_EDITOR_UI_H */
