add_library(editor_core STATIC
	editor_bridge.c
	i18n.c
	encoding.c
	colmodel.c
	fileload.c
	lineedit.c
	keymap.c
	settings.c
	findfiles.c
	app.c
	ui.c
)
target_sources(editor_core PRIVATE sw_backend.c)
if(NOT WIN32)
	target_link_libraries(editor_core PRIVATE Xext)
else()
	target_link_libraries(editor_core PRIVATE gdi32)
endif()
target_include_directories(editor_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(editor_core PUBLIC raven::raven)
if(ENABLE_STRINGZILLA)
	target_link_libraries(editor_core PUBLIC stringzilla_c)
	target_compile_definitions(editor_core PRIVATE SZ_DYNAMIC_DISPATCH=1)
endif()
if(ENABLE_MIMALLOC)
	target_link_libraries(editor_core PUBLIC mimalloc-static)
endif()
target_compile_definitions(editor_core PRIVATE _POSIX_C_SOURCE=200809L)
if(ENABLE_MIMALLOC)
	target_compile_definitions(editor_core PRIVATE RAVEN_EDITOR_HAVE_MIMALLOC=1)
else()
	target_compile_definitions(editor_core PRIVATE RAVEN_EDITOR_HAVE_MIMALLOC=0)
endif()
if(ENABLE_STRINGZILLA)
	target_compile_definitions(editor_core PRIVATE RAVEN_EDITOR_HAVE_STRINGZILLA=1)
else()
	target_compile_definitions(editor_core PRIVATE RAVEN_EDITOR_HAVE_STRINGZILLA=0)
endif()
if(NOT WIN32)
	target_link_libraries(editor_core PUBLIC m)
endif()
set_target_properties(editor_core PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)

add_executable(raven-editor main.c)
target_link_libraries(raven-editor PRIVATE editor_core)
target_compile_definitions(raven-editor PRIVATE _POSIX_C_SOURCE=200809L)
if(WIN32)
	target_sources(raven-editor PRIVATE ${CMAKE_SOURCE_DIR}/packaging/raven-editor.rc)
	set_target_properties(raven-editor PROPERTIES WIN32_EXECUTABLE TRUE)
	if(NOT MSVC)
		# zig cc / MinGW: make the PE subsystem Windows (no console window)
		target_link_options(raven-editor PRIVATE -Wl,--subsystem,windows)
	endif()
endif()
set_target_properties(raven-editor PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)

include(GNUInstallDirs)
install(TARGETS raven-editor RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
