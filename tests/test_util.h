/* Minimal test harness for raven-editor tests (plain C11, no dependencies). */
#ifndef RAVEN_EDITOR_TEST_UTIL_H
#define RAVEN_EDITOR_TEST_UTIL_H

#include <Raven.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(cond) do { \
	g_checks++; \
	if (!(cond)) { \
		g_failures++; \
		printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
	} \
} while (0)

#define CHECK_INT(actual, expected) do { \
	long long a_ = (long long)(actual), e_ = (long long)(expected); \
	g_checks++; \
	if (a_ != e_) { \
		g_failures++; \
		printf("  FAIL %s:%d: %s = %lld, expected %lld\n", __FILE__, __LINE__, #actual, a_, e_); \
	} \
} while (0)

#define CHECK_STR(actual, expected) do { \
	const char* a_ = (actual); \
	const char* e_ = (expected); \
	g_checks++; \
	if (!a_ || strcmp(a_, e_) != 0) { \
		g_failures++; \
		printf("  FAIL %s:%d: %s = \"%s\", expected \"%s\"\n", __FILE__, __LINE__, #actual, a_ ? a_ : "(null)", e_); \
	} \
} while (0)

static inline void test_on_error(RError code, RSeverity severity, const char* detail) {
	fprintf(stderr, "  [Raven error] %s (%s): %s\n", Rerror_to_string(code), Rseverity_to_string(severity), detail ? detail : "");
}

/* Starts Raven without a display and without a GPU (null platform + null backend). */
static inline int test_init_raven(void) {
	RInitDesc desc;
	/* keep assertion strings deterministic even on localized desktops */
	setenv("LC_ALL", "C", 1);
	unsetenv("LANGUAGE");
	memset(&desc, 0, sizeof(desc));
	desc.backend = R_BACKEND_NULL;
	desc.headless = R_TRUE;
	desc.worker_threads = 0;
	Rerror_set_callback(test_on_error);
	if (!Rinit_ex(&desc)) return 0;
	Rset_animations_enabled(R_FALSE);
	return 1;
}

static inline int test_report(const char* name) {
	printf("%s: %d checks, %d failures\n", name, g_checks, g_failures);
	return g_failures == 0 ? 0 : 1;
}

#endif
