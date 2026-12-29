cmake_minimum_required(VERSION 3.16)

project(raven_editor VERSION 0.1.0 DESCRIPTION "Raven Editor - minimal C11 text editor built on Raven" LANGUAGES C)
if(WIN32)
	enable_language(RC)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

option(ENABLE_ASAN "Build with AddressSanitizer" OFF)
option(ENABLE_UBSAN "Build with UndefinedBehaviorSanitizer" OFF)
option(ENABLE_MIMALLOC "Link mimalloc as the allocator (optional, see THIRD_PARTY.md)" OFF)
option(ENABLE_STRINGZILLA "Use StringZilla for find-in-files pre-scan (optional, see THIRD_PARTY.md)" ON)
option(RAVEN_COMPAT_X86 "Build baseline x86-64 binary (SSE2 only; disables StringZilla/AVX/SSE4) for old CPUs" OFF)
if(RAVEN_COMPAT_X86)
	message(STATUS "Raven Editor: compatibility x86-64 build (SSE2 baseline, StringZilla disabled)")
	set(ENABLE_STRINGZILLA OFF CACHE BOOL "" FORCE)
endif()

if(RAVEN_COMPAT_X86 AND NOT WIN32 AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
	# Baseline x86-64 only (SSE2): no AVX/AVX2/AVX-512, no SSE3/SSSE3/SSE4.1/SSE4.2,
	# no BMI/POPCNT/FMA/AES/PCLMUL. This keeps the binary usable on pre-2011 CPUs
	# such as HP ProBook 4421s (Arrandale) that report SIGILL on AVX-capable builds.
	add_compile_options(-march=x86-64 -mtune=generic -mno-avx -mno-avx2 -mno-bmi -mno-bmi2 -mno-sse4.2 -mno-sse4.1 -mno-ssse3 -mno-popcnt -mno-fma -mno-aes -mno-pclmul)
endif()

if((ENABLE_ASAN OR ENABLE_UBSAN) AND ENABLE_MIMALLOC)
	message(STATUS "Raven Editor: sanitizer build requested, disabling mimalloc override")
	set(ENABLE_MIMALLOC OFF)
endif()

if(ENABLE_ASAN OR ENABLE_UBSAN)
	set(_san_flags "")
	if(ENABLE_ASAN)
		list(APPEND _san_flags -fsanitize=address -fno-omit-frame-pointer)
	endif()
	if(ENABLE_UBSAN)
		list(APPEND _san_flags -fsanitize=undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
	endif()
	add_compile_options(${_san_flags})
	add_link_options(${_san_flags})
endif()

# Optional performance libraries (default OFF; see THIRD_PARTY.md and BENCH.md).
if(ENABLE_MIMALLOC)
	set(MI_BUILD_SHARED OFF CACHE BOOL "" FORCE)
	set(MI_BUILD_STATIC ON CACHE BOOL "" FORCE)
	set(MI_BUILD_OBJECT OFF CACHE BOOL "" FORCE)
	set(MI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
	set(MI_OVERRIDE ON CACHE BOOL "" FORCE)
	set(MI_OVERRIDE_CXX OFF CACHE BOOL "" FORCE)
	set(MI_INSTALL_TOPLEVEL OFF CACHE BOOL "" FORCE)
	add_subdirectory(third_party/mimalloc EXCLUDE_FROM_ALL)
endif()

if(ENABLE_STRINGZILLA)
	file(GLOB STRINGZILLA_C_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stringzilla/c/stringzilla/*.c")
	add_library(stringzilla_c STATIC ${STRINGZILLA_C_SOURCES})
	target_include_directories(stringzilla_c PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stringzilla/include")
	target_compile_definitions(stringzilla_c PRIVATE SZ_DYNAMIC_DISPATCH=1)
	if(ENABLE_UBSAN)
		# upstream StringZilla kernels do intentional unaligned loads; alignment UBSan flags them
		target_compile_options(stringzilla_c PRIVATE -fno-sanitize=alignment)
	endif()
	if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
		# Same approach as StringZilla's own CMake: an old baseline plus per-function target
		# attributes in the kernels, masked at run time by the dispatch table.
		target_compile_options(stringzilla_c PRIVATE -march=ivybridge)
		target_compile_definitions(stringzilla_c PRIVATE SZ_IS_64BIT_X86_=1 SZ_IS_64BIT_ARM_=0
			SZ_USE_WESTMERE=1 SZ_USE_HASWELL=1 SZ_USE_SKYLAKE=1 SZ_USE_ICELAKE=1)
	endif()
	set_target_properties(stringzilla_c PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
endif()

# Raven is vendored under third_party/raven (pinned commit, see THIRD_PARTY.md).
# Only the library target is built here; Raven's examples/tests/tools are off.
set(RAVEN_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(RAVEN_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(RAVEN_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(RAVEN_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(RAVEN_BUILD_WEB OFF CACHE BOOL "" FORCE)
set(RAVEN_WAYLAND OFF CACHE BOOL "" FORCE)
set(RAVEN_BUILD_FUZZERS OFF CACHE BOOL "" FORCE)
set(RAVEN_FETCH_VULKAN_HEADERS ON CACHE BOOL "" FORCE)
add_subdirectory(third_party/raven)

enable_testing()
if(NOT WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
	add_subdirectory(tests)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/CMakeLists.txt")
	add_subdirectory(src)
endif()
include(GNUInstallDirs)
if(NOT WIN32)
	install(FILES packaging/raven-editor.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
	install(FILES assets/raven-editor.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)
	install(FILES assets/raven-editor.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
endif()
if(NOT WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/bench/CMakeLists.txt")
	add_subdirectory(bench)
endif()
