/* sw_backend.h - X11 CPU software renderer for Raven (Linux). */
#ifndef RAVEN_EDITOR_SW_BACKEND_H
#define RAVEN_EDITOR_SW_BACKEND_H

/* Registers the software backend with Raven. Call before Rinit_ex and use
 * R_BACKEND_CUSTOM. Returns 1 when available on this platform. */
int sw_backend_available(void);
void sw_backend_register(void);

#endif
