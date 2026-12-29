/*
 * main.c - raven-editor entry point.
 *
 * Usage: raven-editor [file...]
 * Environment (automated runs):
 *   RAVEN_EDITOR_FRAMES=N    render N frames, optionally save a capture, exit
 *   RAVEN_EDITOR_CAPTURE=path  write the last frame as a binary PPM
 */
#include "app.h"
#include "ui.h"
#include "sw_backend.h"

#include <Raven.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#ifdef _WIN32
static int win_exe_dir(char* out, size_t cap) {
	DWORD n = GetModuleFileNameA(NULL, out, (DWORD)cap);
	char* slash;
	if (n == 0 || n >= cap) return 0;
	slash = strrchr(out, '\\');
	if (!slash) slash = strrchr(out, '/');
	if (slash) *slash = '\0';
	else out[0] = '\0';
	return 1;
}

static int win_file_exists(const char* path) {
	DWORD attributes = GetFileAttributesA(path);
	return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

/* Is there a Vulkan driver registered other than our bundled software one? */
static int win_has_other_vulkan_driver(const char* our_icd) {
	HKEY key;
	DWORD index = 0;
	char name[1024];
	int other = 0;
	if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Khronos\\Vulkan\\Drivers", 0, KEY_READ, &key) != ERROR_SUCCESS) return 0;
	for (;;) {
		DWORD name_len = sizeof(name);
		if (RegEnumValueA(key, index++, name, &name_len, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
		if (_stricmp(name, our_icd) != 0) {
			other = 1;
			break;
		}
	}
	RegCloseKey(key);
	return other;
}

/*
 * Software Vulkan fallback for machines without a Vulkan capable GPU: the
 * Windows package ships vulkan-1.dll, vulkan_lvp.dll (Mesa lavapipe) and
 * lvp_icd.x86_64.json next to the executable. The loader ignores the
 * VK_ICD_FILENAMES/VK_DRIVER_FILES environment variables when the process is
 * elevated, so the manifest is also registered under
 * HKLM\SOFTWARE\Khronos\Vulkan\Drivers when allowed.
 */
static int win_prepare_lavapipe(void) {
	char dir[1024], icd[1200], dll[1200];
	HKEY key;
	DWORD zero = 0;
	if (!win_exe_dir(dir, sizeof(dir))) return 0;
	snprintf(icd, sizeof(icd), "%s\\lvp_icd.x86_64.json", dir);
	snprintf(dll, sizeof(dll), "%s\\vulkan_lvp.dll", dir);
	if (!win_file_exists(icd) || !win_file_exists(dll)) return 0;
	SetEnvironmentVariableA("VK_ICD_FILENAMES", icd);
	SetEnvironmentVariableA("VK_DRIVER_FILES", icd);
	if (RegCreateKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Khronos\\Vulkan\\Drivers", 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL) == ERROR_SUCCESS) {
		RegSetValueExA(key, icd, 0, REG_DWORD, (const BYTE*)&zero, sizeof(zero));
		RegCloseKey(key);
	}
	return 1;
}

static int win_lavapipe_available(char* icd_out, size_t cap) {
	char dir[1024], icd[1200], dll[1200];
	if (!win_exe_dir(dir, sizeof(dir))) return 0;
	snprintf(icd, sizeof(icd), "%s\\lvp_icd.x86_64.json", dir);
	snprintf(dll, sizeof(dll), "%s\\vulkan_lvp.dll", dir);
	if (!win_file_exists(icd) || !win_file_exists(dll)) return 0;
	if (icd_out && cap) snprintf(icd_out, cap, "%s", icd);
	return 1;
}
#endif

static void on_error(RError code, RSeverity severity, const char* detail) {
	fprintf(stderr, "[Raven] %s (%s): %s\n", Rerror_to_string(code), Rseverity_to_string(severity), detail ? detail : "");
}

static int write_ppm(Rid window, const char* path) {
	int width = 0, height = 0, i;
	uint8_t* pixels = Rwindow_capture(window, &width, &height);
	FILE* file;
	if (!pixels) return 0;
	file = fopen(path, "wb");
	if (!file) {
		Rpixels_free(pixels);
		return 0;
	}
	fprintf(file, "P6\n%d %d\n255\n", width, height);
	for (i = 0; i < width * height; i++) fwrite(pixels + i * 4, 1, 3, file);
	fclose(file);
	Rpixels_free(pixels);
	return 1;
}

int main(int argc, char** argv) {
	RInitDesc desc;
	App app;
	int i;
	int renderer_fallback = 0;
	const char* frames_env;
#ifndef _WIN32
	/* No DISPLAY in the environment (e.g. started from a bare shell): use the first
	 * local X server socket, if there is one. */
	if (!getenv("DISPLAY") || !getenv("DISPLAY")[0]) {
		int n;
		for (n = 0; n < 10; n++) {
			char sock[64], disp[8];
			snprintf(sock, sizeof(sock), "/tmp/.X11-unix/X%d", n);
			if (access(sock, F_OK) == 0) {
				snprintf(disp, sizeof(disp), ":%d", n);
				setenv("DISPLAY", disp, 1);
				break;
			}
		}
	}
#endif
	if (!app_init(&app, 0)) {
		fprintf(stderr, "raven-editor: cannot initialize application state\n");
		return 1;
	}
	/* Settings are loaded before Raven starts so the UI language and the
	 * theme from the config file are known when the window is built. */
	app_load_settings(&app);
	memset(&desc, 0, sizeof(desc));
	desc.backend = R_BACKEND_DEFAULT;
	{
		/* Renderer precedence: RAVEN_BACKEND=null|vulkan|software, else config renderer=software|vulkan. */
		const char* backend = getenv("RAVEN_BACKEND");
		int want_vulkan = 0;
		int use_null = 0;
		if (backend && backend[0]) {
			if (strcmp(backend, "null") == 0) use_null = 1;
			else if (strcmp(backend, "vulkan") == 0) want_vulkan = 1;
			else if (strcmp(backend, "software") == 0) want_vulkan = 0;
			else want_vulkan = 0;
		} else {
			want_vulkan = app.settings.renderer == 1;
		}
		if (use_null) {
			desc.backend = R_BACKEND_NULL;
			desc.headless = R_TRUE;
		} else if (want_vulkan) {
			desc.backend = R_BACKEND_VULKAN;
		} else {
			sw_backend_register();
			desc.backend = R_BACKEND_CUSTOM;
		}
	}
	desc.app_name = "raven-editor";
	Rerror_set_callback(on_error);
	{
		int initialized;
#ifdef _WIN32
		int lavapipe_ready = 0;
		if (desc.backend == R_BACKEND_VULKAN || desc.backend == R_BACKEND_DEFAULT) {
			char icd[1200];
			if (win_lavapipe_available(icd, sizeof(icd)) && !win_has_other_vulkan_driver(icd)) {
				lavapipe_ready = win_prepare_lavapipe();
			}
		}
		initialized = Rinit_ex(&desc);
		if (!initialized && (desc.backend == R_BACKEND_VULKAN || desc.backend == R_BACKEND_DEFAULT) && !lavapipe_ready) {
			if (win_lavapipe_available(NULL, 0) && win_prepare_lavapipe()) {
				fprintf(stderr, "raven-editor: retrying with the bundled software Vulkan driver (lavapipe)\n");
				initialized = Rinit_ex(&desc);
			}
		}
#else
		initialized = Rinit_ex(&desc);
#endif
		if (!initialized && desc.backend == R_BACKEND_VULKAN) {
			/* GPU backend failed: transparently fall back to the CPU renderer. */
			fprintf(stderr, "raven-editor: Vulkan initialization failed; falling back to software rendering\n");
			sw_backend_register();
			desc.backend = R_BACKEND_CUSTOM;
			desc.headless = R_FALSE;
			initialized = Rinit_ex(&desc);
			if (initialized) renderer_fallback = 1;
		}
		if (!initialized) {
			const char* hint = i18n_get(app.lang, STR_X11_HINT);
			fprintf(stderr, "raven-editor: cannot start Raven\n%s\n", hint);
#ifdef _WIN32
			/* GUI subsystem has no console: show the reason unless an automated run asked for silence */
			if (!getenv("RAVEN_EDITOR_FRAMES") && !getenv("RAVEN_EDITOR_NO_MSGBOX"))
				MessageBoxA(NULL, hint, "Raven Editor", MB_ICONERROR | MB_OK);
#endif
			return 1;
		}
	}
	if (app_create_window(&app) == R_INVALID_ID) {
		fprintf(stderr, "raven-editor: cannot create the window\n");
		Rshutdown();
		return 1;
	}
	app_apply_settings(&app);
	for (i = 1; i < argc; i++) {
		if (argv[i][0] == '-') continue;
		app_open_path(&app, argv[i]);
	}
	if (app.doc_count == 0) app_new_tab(&app, NULL);
	if (app.config_load_result == SETTINGS_LOAD_CORRUPT) {
		app_set_status(&app, i18n_get(app.lang, STR_CONFIG_CORRUPT_FMT), app.config_warnings);
	} else if (app.config_load_result == SETTINGS_LOAD_PARTIAL) {
		app_set_status(&app, i18n_get(app.lang, STR_CONFIG_PARTIAL_FMT), app.config_warnings);
	} else if (argc <= 1) {
		app_set_status(&app, "%s", i18n_get(app.lang, STR_READY));
	}
	if (renderer_fallback) app_set_status(&app, "%s", i18n_get(app.lang, STR_RENDERER_FALLBACK));
	Rwindow_show(app.window);
	if (getenv("RAVEN_EDITOR_SHOW_SETTINGS")) {
		Rdraw_frame();
		ui_open_settings_dialog(&app);
	}

	frames_env = getenv("RAVEN_EDITOR_FRAMES");
	if (frames_env) {
		int frames = atoi(frames_env);
		const char* capture = getenv("RAVEN_EDITOR_CAPTURE");
		for (i = 0; i < frames && Ris_running(); i++) {
			Rwindow_request_redraw(app.window);
			Rwait_frame(0.01);
		}
		if (capture && Rwindow_is_valid(app.window)) write_ppm(app.window, capture);
	} else {
		while (Rwait_frame(-1.0)) {
		}
	}
	app_save_window_size(&app);
	app_shutdown(&app);
	Rshutdown();
	return 0;
}
