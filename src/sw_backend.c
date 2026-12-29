/*
 * sw_backend.c - X11 CPU software renderer for Raven.
 *
 * Raven's public custom-backend interface hands a flat list of primitives
 * (rounded rects, glyph quads, shadows, lines, triangles, curves). Matching
 * the reference ui.frag shader with a small CPU rasterizer avoids loading a
 * Vulkan ICD, its LLVM compiler and GPU driver state: startup, memory use
 * and idle cost drop sharply, which is especially useful over RDP.
 */
#include "sw_backend.h"

#include <Raven.h>
#include <raven/raven_backend.h>

#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XShm.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <pthread.h>
#endif

typedef struct SwTexture {
	Rid id;
	Ruint width, height;
	RTextureFormat format;
	int linear;
	uint8_t* pixels;
} SwTexture;

typedef struct SwSurface {
	Rid window;
#ifdef _WIN32
	HWND hwnd;
	HDC memdc;
	HBITMAP bitmap;
#else
	Display* display;
	Window xwindow;
	GC gc;
	XImage* image;
	int use_shm;
	int shm_attached;
	XShmSegmentInfo shm;
	int rshift, gshift, bshift;
	unsigned long rmask, gmask, bmask;
#endif
	Ruint width, height;
	uint32_t* fb;
	int fast_bgrx;
	int native_target; /* fb points directly into the platform pixel buffer */
} SwSurface;

#ifdef _WIN32
static SRWLOCK g_lock = SRWLOCK_INIT;
static void sw_lock(void) { AcquireSRWLockExclusive(&g_lock); }
static void sw_unlock(void) { ReleaseSRWLockExclusive(&g_lock); }
#else
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static void sw_lock(void) { pthread_mutex_lock(&g_lock); }
static void sw_unlock(void) { pthread_mutex_unlock(&g_lock); }
#endif
static SwTexture* g_textures;
static size_t g_texture_count, g_texture_cap;
static SwSurface** g_surfaces;
static size_t g_surface_count, g_surface_cap;
#ifndef _WIN32
static Display* g_display;
#endif

static SwTexture* sw_find_texture(Rid id) {
	size_t i;
	for (i = 0; i < g_texture_count; i++)
		if (g_textures[i].id == id) return &g_textures[i];
	return NULL;
}

static SwSurface* sw_find_surface(Rid window) {
	size_t i;
	for (i = 0; i < g_surface_count; i++)
		if (g_surfaces[i] && g_surfaces[i]->window == window) return g_surfaces[i];
	return NULL;
}

#ifndef _WIN32
static int sw_mask_shift(unsigned long mask) {
	int shift = 0;
	if (!mask) return 0;
	while ((mask & 1ul) == 0ul) {
		mask >>= 1;
		shift++;
	}
	return shift;
}
#endif

static void sw_surface_free_buffers(SwSurface* s) {
	if (!s) return;
	if (!s->native_target) free(s->fb);
	s->fb = NULL;
	s->native_target = 0;
#ifdef _WIN32
	if (s->memdc) { DeleteDC(s->memdc); s->memdc = NULL; }
	if (s->bitmap) { DeleteObject(s->bitmap); s->bitmap = NULL; }
#else
	if (s->shm_attached && s->display) {
		XShmDetach(s->display, &s->shm);
		XSync(s->display, False);
		shmdt(s->shm.shmaddr);
		shmctl(s->shm.shmid, IPC_RMID, NULL);
		s->shm_attached = 0;
	}
	if (s->image) {
		if (s->use_shm) s->image->data = NULL; /* owned by the shm segment */
		XDestroyImage(s->image);
		s->image = NULL;
	}
	s->use_shm = 0;
#endif
}

static int sw_surface_alloc(SwSurface* s, Ruint width, Ruint height) {
	if (!s || width == 0 || height == 0) return 0;
	sw_surface_free_buffers(s);
#ifdef _WIN32
	{
		BITMAPINFO bmi;
		void* bits = NULL;
		if (!s->hwnd) return 0;
		memset(&bmi, 0, sizeof(bmi));
		bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		bmi.bmiHeader.biWidth = (LONG)width;
		bmi.bmiHeader.biHeight = -(LONG)height; /* top-down */
		bmi.bmiHeader.biPlanes = 1;
		bmi.bmiHeader.biBitCount = 32;
		bmi.bmiHeader.biCompression = BI_RGB;
		s->bitmap = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
		if (!s->bitmap || !bits) {
			if (s->bitmap) { DeleteObject(s->bitmap); s->bitmap = NULL; }
			return 0;
		}
		s->memdc = CreateCompatibleDC(NULL);
		if (!s->memdc) {
			DeleteObject(s->bitmap);
			s->bitmap = NULL;
			return 0;
		}
		SelectObject(s->memdc, s->bitmap);
		s->fb = (uint32_t*)bits;
		s->fast_bgrx = 1;
		s->native_target = 1;
		s->width = width;
		s->height = height;
		return 1;
	}
#else
	{
		Visual* visual = NULL;
		int depth = 0;
		XWindowAttributes attrs;
		char* data;
		if (!s->display || !s->xwindow) return 0;
		if (XGetWindowAttributes(s->display, s->xwindow, &attrs)) {
			visual = attrs.visual;
			depth = attrs.depth;
		}
		if (!visual) {
			int screen = DefaultScreen(s->display);
			visual = DefaultVisual(s->display, screen);
			depth = DefaultDepth(s->display, screen);
		}
		s->rmask = visual->red_mask;
		s->gmask = visual->green_mask;
		s->bmask = visual->blue_mask;
		s->rshift = sw_mask_shift(s->rmask);
		s->gshift = sw_mask_shift(s->gmask);
		s->bshift = sw_mask_shift(s->bmask);
		s->fast_bgrx = (depth == 24 && s->rmask == 0xff0000ul && s->gmask == 0x00ff00ul && s->bmask == 0x0000fful);
		/* Prefer MIT-SHM: render straight into server-shared memory with no Xlib
		 * copy buffer; fall back to XPutImage when the extension is unavailable. */
		if (XShmQueryExtension(s->display)) {
			memset(&s->shm, 0, sizeof(s->shm));
			s->image = XShmCreateImage(s->display, visual, (unsigned)depth, ZPixmap, NULL, &s->shm, width, height);
			if (s->image) {
				s->shm.shmid = shmget(IPC_PRIVATE, (size_t)s->image->bytes_per_line * (size_t)height, IPC_CREAT | 0600);
				if (s->shm.shmid >= 0) {
					s->shm.shmaddr = (char*)shmat(s->shm.shmid, NULL, 0);
					if (s->shm.shmaddr != (char*)-1) {
						s->shm.readOnly = False;
						s->image->data = s->shm.shmaddr;
						if (XShmAttach(s->display, &s->shm)) {
							XSync(s->display, False);
							s->use_shm = 1;
							s->shm_attached = 1;
						} else {
							shmdt(s->shm.shmaddr);
						}
					} else {
						shmctl(s->shm.shmid, IPC_RMID, NULL);
					}
				}
				if (!s->use_shm) {
					s->image->data = NULL;
					XDestroyImage(s->image);
					s->image = NULL;
				}
			}
		}
		if (!s->image) {
			data = (char*)calloc((size_t)width * (size_t)height, 4);
			if (!data) return 0;
			s->image = XCreateImage(s->display, visual, (unsigned)depth, ZPixmap, 0, data, width, height, 32, 0);
			if (!s->image) {
				free(data);
				return 0;
			}
		}
		if (s->fast_bgrx && s->image->bytes_per_line == width * 4) {
			s->fb = (uint32_t*)s->image->data;
			s->native_target = 1;
		} else {
			s->fast_bgrx = 0;
			s->fb = (uint32_t*)calloc((size_t)width * (size_t)height, 4);
			if (!s->fb) {
				if (s->shm_attached) {
					XShmDetach(s->display, &s->shm);
					XSync(s->display, False);
					shmdt(s->shm.shmaddr);
					shmctl(s->shm.shmid, IPC_RMID, NULL);
					s->shm_attached = 0;
				}
				if (s->use_shm) s->image->data = NULL;
				XDestroyImage(s->image);
				s->image = NULL;
				return 0;
			}
		}
		s->width = width;
		s->height = height;
		return 1;
	}
#endif
}

/* ------------------------------------------------------------------------- */
/*  Color helpers                                                            */
/* ------------------------------------------------------------------------- */

typedef struct SwColor {
	float r, g, b, a; /* premultiplied */
} SwColor;

static inline SwColor sw_color(uint32_t c) {
	float a = (float)((c >> 24) & 255u) / 255.0f;
	SwColor out;
	out.r = (float)(c & 255u) / 255.0f * a;
	out.g = (float)((c >> 8) & 255u) / 255.0f * a;
	out.b = (float)((c >> 16) & 255u) / 255.0f * a;
	out.a = a;
	return out;
}

static inline uint32_t sw_surface_pack(const SwSurface* s, int r, int g, int b, int a) {
	if (r < 0) r = 0; else if (r > 255) r = 255;
	if (g < 0) g = 0; else if (g > 255) g = 255;
	if (b < 0) b = 0; else if (b > 255) b = 255;
	if (s && s->fast_bgrx) return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
	if (a < 0) a = 0; else if (a > 255) a = 255;
	return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
}

static inline void sw_blend_px(const SwSurface* s, uint32_t* dst, float sr, float sg, float sb, float sa) {
	float inv, dr, dg, db;
	uint32_t p;
	if (sa <= 0.0f) return;
	if (sa > 1.0f) sa = 1.0f;
	p = *dst;
	if (s->fast_bgrx) {
		dr = (float)((p >> 16) & 255u);
		dg = (float)((p >> 8) & 255u);
		db = (float)(p & 255u);
	} else {
		dr = (float)(p & 255u);
		dg = (float)((p >> 8) & 255u);
		db = (float)((p >> 16) & 255u);
	}
	inv = 1.0f - sa;
	*dst = sw_surface_pack(s, (int)(sr * 255.0f + dr * inv + 0.5f),
		(int)(sg * 255.0f + dg * inv + 0.5f),
		(int)(sb * 255.0f + db * inv + 0.5f), 255);
}

static inline void sw_fill_opaque(SwSurface* s, int x0, int y0, int x1, int y1, uint32_t color) {
	int y;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > (int)s->width) x1 = (int)s->width;
	if (y1 > (int)s->height) y1 = (int)s->height;
	if (x0 >= x1 || y0 >= y1) return;
	for (y = y0; y < y1; y++) {
		uint32_t* row = s->fb + (size_t)y * s->width;
		int x;
		for (x = x0; x < x1; x++) row[x] = color;
	}
}

/* ------------------------------------------------------------------------- */
/*  Texture sampling                                                         */
/* ------------------------------------------------------------------------- */

static inline void sw_sample(const SwTexture* t, float u, float v, float out[4]) {
	float fx, fy;
	int x0, y0, x1, y1;
	float tx, ty;
	if (!t || !t->pixels || t->width == 0 || t->height == 0) {
		out[0] = out[1] = out[2] = out[3] = 1.0f;
		return;
	}
	fx = u * (float)t->width - 0.5f;
	fy = v * (float)t->height - 0.5f;
	if (!t->linear) {
		int ix = (int)floorf(fx + 0.5f);
		int iy = (int)floorf(fy + 0.5f);
		if (ix < 0) ix = 0; else if (ix >= (int)t->width) ix = (int)t->width - 1;
		if (iy < 0) iy = 0; else if (iy >= (int)t->height) iy = (int)t->height - 1;
		if (t->format == R_TEXTURE_ALPHA8) {
			float a = (float)t->pixels[(size_t)iy * t->width + (size_t)ix] / 255.0f;
			out[0] = out[1] = out[2] = 1.0f;
			out[3] = a;
		} else {
			const uint8_t* p = t->pixels + ((size_t)iy * t->width + (size_t)ix) * 4;
			out[0] = (float)p[0] / 255.0f;
			out[1] = (float)p[1] / 255.0f;
			out[2] = (float)p[2] / 255.0f;
			out[3] = (float)p[3] / 255.0f;
		}
		return;
	}
	x0 = (int)floorf(fx);
	y0 = (int)floorf(fy);
	tx = fx - (float)x0;
	ty = fy - (float)y0;
	x1 = x0 + 1;
	y1 = y0 + 1;
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 < 0) x1 = 0;
	if (y1 < 0) y1 = 0;
	if (x0 >= (int)t->width) x0 = (int)t->width - 1;
	if (y0 >= (int)t->height) y0 = (int)t->height - 1;
	if (x1 >= (int)t->width) x1 = (int)t->width - 1;
	if (y1 >= (int)t->height) y1 = (int)t->height - 1;
	if (t->format == R_TEXTURE_ALPHA8) {
		const uint8_t* p = t->pixels;
		float a00 = (float)p[(size_t)y0 * t->width + (size_t)x0];
		float a10 = (float)p[(size_t)y0 * t->width + (size_t)x1];
		float a01 = (float)p[(size_t)y1 * t->width + (size_t)x0];
		float a11 = (float)p[(size_t)y1 * t->width + (size_t)x1];
		float top = a00 + (a10 - a00) * tx;
		float bot = a01 + (a11 - a01) * tx;
		out[0] = out[1] = out[2] = 1.0f;
		out[3] = (top + (bot - top) * ty) / 255.0f;
	} else {
		const uint8_t* p = t->pixels;
		int c;
		for (c = 0; c < 4; c++) {
			float v00 = (float)p[((size_t)y0 * t->width + (size_t)x0) * 4 + c];
			float v10 = (float)p[((size_t)y0 * t->width + (size_t)x1) * 4 + c];
			float v01 = (float)p[((size_t)y1 * t->width + (size_t)x0) * 4 + c];
			float v11 = (float)p[((size_t)y1 * t->width + (size_t)x1) * 4 + c];
			float top = v00 + (v10 - v00) * tx;
			float bot = v01 + (v11 - v01) * tx;
			out[c] = (top + (bot - top) * ty) / 255.0f;
		}
	}
}

/* ------------------------------------------------------------------------- */
/*  Signed distances (same formulas as the reference ui.frag)                */
/* ------------------------------------------------------------------------- */

static inline float sd_round_box(float px, float py, float hx, float hy, const float r[4]) {
	float radius = px < 0.0f ? (py < 0.0f ? r[0] : r[3]) : (py < 0.0f ? r[1] : r[2]);
	float qx, qy;
	radius = fminf(radius, fminf(hx, hy));
	qx = fabsf(px) - hx + radius;
	qy = fabsf(py) - hy + radius;
	if (qx <= 0.0f || qy <= 0.0f) return fmaxf(qx, qy) - radius;
	return sqrtf(qx * qx + qy * qy) - radius;
}

static inline float sd_segment(float px, float py, float ax, float ay, float bx, float by) {
	float pax = px - ax, pay = py - ay;
	float bax = bx - ax, bay = by - ay;
	float denom = bax * bax + bay * bay;
	float h = denom > 1e-6f ? (pax * bax + pay * bay) / denom : 0.0f;
	float dx, dy;
	if (h < 0.0f) h = 0.0f; else if (h > 1.0f) h = 1.0f;
	dx = pax - bax * h;
	dy = pay - bay * h;
	return sqrtf(dx * dx + dy * dy);
}

static inline float sd_triangle(float px, float py, float x0, float y0, float x1, float y1, float x2, float y2) {
	float e0x = x1 - x0, e0y = y1 - y0;
	float e1x = x2 - x1, e1y = y2 - y1;
	float e2x = x0 - x2, e2y = y0 - y2;
	float v0x = px - x0, v0y = py - y0;
	float v1x = px - x1, v1y = py - y1;
	float v2x = px - x2, v2y = py - y2;
	float h0 = (v0x * e0x + v0y * e0y) / fmaxf(e0x * e0x + e0y * e0y, 1e-6f);
	float h1 = (v1x * e1x + v1y * e1y) / fmaxf(e1x * e1x + e1y * e1y, 1e-6f);
	float h2 = (v2x * e2x + v2y * e2y) / fmaxf(e2x * e2x + e2y * e2y, 1e-6f);
	float pq0x, pq0y, pq1x, pq1y, pq2x, pq2y;
	float d0x, d0y, d1x, d1y, d2x, d2y;
	float s, dx, dy;
	if (h0 < 0.0f) h0 = 0.0f; else if (h0 > 1.0f) h0 = 1.0f;
	if (h1 < 0.0f) h1 = 0.0f; else if (h1 > 1.0f) h1 = 1.0f;
	if (h2 < 0.0f) h2 = 0.0f; else if (h2 > 1.0f) h2 = 1.0f;
	pq0x = v0x - e0x * h0; pq0y = v0y - e0y * h0;
	pq1x = v1x - e1x * h1; pq1y = v1y - e1y * h1;
	pq2x = v2x - e2x * h2; pq2y = v2y - e2y * h2;
	s = (e0x * e2y - e0y * e2x) < 0.0f ? -1.0f : 1.0f;
	d0x = pq0x * pq0x + pq0y * pq0y;
	d0y = s * (v0x * e0y - v0y * e0x);
	d1x = pq1x * pq1x + pq1y * pq1y;
	d1y = s * (v1x * e1y - v1y * e1x);
	d2x = pq2x * pq2x + pq2y * pq2y;
	d2y = s * (v2x * e2y - v2y * e2x);
	if (d1x < d0x || (d1x == d0x && d1y < d0y)) { d0x = d1x; d0y = d1y; }
	if (d2x < d0x || (d2x == d0x && d2y < d0y)) { d0x = d2x; d0y = d2y; }
	dx = sqrtf(d0x);
	dy = d0y < 0.0f ? -1.0f : (d0y > 0.0f ? 1.0f : 0.0f);
	return -dx * dy;
}

static inline float smoothstepf(float a, float b, float x) {
	float t = (x - a) / (b - a);
	if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
	return t * t * (3.0f - 2.0f * t);
}

static inline int sw_is_integer_rect(const float r[4]) {
	return fabsf(r[0] - floorf(r[0] + 0.5f)) < 0.001f &&
		fabsf(r[1] - floorf(r[1] + 0.5f)) < 0.001f &&
		fabsf(r[2] - floorf(r[2] + 0.5f)) < 0.001f &&
		fabsf(r[3] - floorf(r[3] + 0.5f)) < 0.001f;
}

static void sw_draw_instance(SwSurface* s, const RDrawInstance* in, const SwTexture* tex) {
	unsigned kind = in->flags & R_PRIM_MASK;
	int textured = (in->flags & R_INSTANCE_TEXTURED) != 0;
	float bx0, by0, bx1, by1;
	float clipx0, clipy0, clipx1, clipy1;
	int ix0, iy0, ix1, iy1, x, y;
	SwColor color = sw_color(in->color);
	SwColor border = sw_color(in->border_color);
	float rw = in->rect[2] - in->rect[0], rh = in->rect[3] - in->rect[1];
	float hx = rw * 0.5f, hy = rh * 0.5f;
	float cx = in->rect[0] + hx, cy = in->rect[1] + hy;
	float inv_w = rw > 1e-6f ? 1.0f / rw : 0.0f;
	float inv_h = rh > 1e-6f ? 1.0f / rh : 0.0f;
	float u0 = in->uv[0], v0 = in->uv[1], u1 = in->uv[2], v1 = in->uv[3];
	float radii[4];

	radii[0] = in->radii[0]; radii[1] = in->radii[1]; radii[2] = in->radii[2]; radii[3] = in->radii[3];
	clipx0 = in->clip[0]; clipy0 = in->clip[1]; clipx1 = in->clip[2]; clipy1 = in->clip[3];

	/* Fast path: opaque, untextured, square-cornered, borderless axis-aligned rect. */
	if (kind == R_PRIM_RECT && !textured && in->border_width <= 0.0f && sw_is_integer_rect(in->rect) &&
		radii[0] <= 0.0f && radii[1] <= 0.0f && radii[2] <= 0.0f && radii[3] <= 0.0f &&
		color.a >= 0.999f) {
		uint32_t c = sw_surface_pack(s, (int)(color.r * 255.0f + 0.5f), (int)(color.g * 255.0f + 0.5f),
			(int)(color.b * 255.0f + 0.5f), 255);
		int fx0 = (int)floorf(in->rect[0] + 0.5f), fy0 = (int)floorf(in->rect[1] + 0.5f);
		int fx1 = (int)floorf(in->rect[2] + 0.5f), fy1 = (int)floorf(in->rect[3] + 0.5f);
		int cix0, ciy0, cix1, ciy1;
		if (in->clip[0] > (float)fx0) fx0 = (int)ceilf(in->clip[0] - 0.5f);
		if (in->clip[1] > (float)fy0) fy0 = (int)ceilf(in->clip[1] - 0.5f);
		if (in->clip[2] < (float)fx1) fx1 = (int)ceilf(in->clip[2] - 0.5f);
		if (in->clip[3] < (float)fy1) fy1 = (int)ceilf(in->clip[3] - 0.5f);
		cix0 = fx0 < 0 ? 0 : fx0; ciy0 = fy0 < 0 ? 0 : fy0;
		cix1 = fx1 > (int)s->width ? (int)s->width : fx1;
		ciy1 = fy1 > (int)s->height ? (int)s->height : fy1;
		sw_fill_opaque(s, cix0, ciy0, cix1, ciy1, c);
		return;
	}

	/* Rounded/bordered solid RECT: fill the pure interior spans per row and
	 * evaluate the reference SDF only on the narrow border/edge bands. */
	if (kind == R_PRIM_RECT && !textured) {
		float T = in->border_width > 0.0f ? in->border_width + 0.5f : 0.5f;
		int opaque = color.a >= 0.999f;
		uint32_t fill = 0;
		float fx0 = in->rect[0] - 0.5f, fy0 = in->rect[1] - 0.5f;
		float fx1 = in->rect[2] + 0.5f, fy1 = in->rect[3] + 0.5f;
		int rx0, ry0, rx1, ry1;
		if (fx0 < in->clip[0]) fx0 = in->clip[0];
		if (fy0 < in->clip[1]) fy0 = in->clip[1];
		if (fx1 > in->clip[2]) fx1 = in->clip[2];
		if (fy1 > in->clip[3]) fy1 = in->clip[3];
		if (fx0 < 0.0f) fx0 = 0.0f;
		if (fy0 < 0.0f) fy0 = 0.0f;
		if (fx1 > (float)s->width) fx1 = (float)s->width;
		if (fy1 > (float)s->height) fy1 = (float)s->height;
		rx0 = (int)ceilf(fx0 - 0.5f); ry0 = (int)ceilf(fy0 - 0.5f);
		rx1 = (int)ceilf(fx1 - 0.5f); ry1 = (int)ceilf(fy1 - 0.5f);
		if (rx0 < 0) rx0 = 0;
		if (ry0 < 0) ry0 = 0;
		if (rx1 > (int)s->width) rx1 = (int)s->width;
		if (ry1 > (int)s->height) ry1 = (int)s->height;
		if (rx0 < rx1 && ry0 < ry1) {
			if (opaque) fill = sw_surface_pack(s, (int)(color.r * 255.0f + 0.5f),
				(int)(color.g * 255.0f + 0.5f), (int)(color.b * 255.0f + 0.5f), 255);
			for (y = ry0; y < ry1; y++) {
				float py = (float)y + 0.5f;
				uint32_t* row = s->fb + (size_t)y * s->width;
				int core_l = rx0, core_r = rx1;
				int x;
				while (core_l < core_r) {
					float px = (float)core_l + 0.5f;
					float d;
					if (px < clipx0 || px >= clipx1) break;
					d = sd_round_box(px - cx, py - cy, hx, hy, radii);
					if (d <= -T) break;
					core_l++;
				}
				while (core_r > core_l) {
					float px = (float)core_r - 0.5f;
					float d;
					if (px < clipx0 || px >= clipx1) { core_r--; continue; }
					d = sd_round_box(px - cx, py - cy, hx, hy, radii);
					if (d <= -T) break;
					core_r--;
				}
				if (core_l < core_r) {
					if (opaque) {
						for (x = core_l; x < core_r; x++) row[x] = fill;
					} else {
						for (x = core_l; x < core_r; x++) sw_blend_px(s, &row[x], color.r, color.g, color.b, color.a);
					}
				}
				{
					int ranges[2][2];
					if (core_l < core_r) {
						ranges[0][0] = rx0; ranges[0][1] = core_l;
						ranges[1][0] = core_r; ranges[1][1] = rx1;
					} else {
						ranges[0][0] = rx0; ranges[0][1] = rx1;
						ranges[1][0] = rx1; ranges[1][1] = rx1;
					}
					{
						int ri;
						for (ri = 0; ri < 2; ri++) {
							for (x = ranges[ri][0]; x < ranges[ri][1]; x++) {
								SwColor c = color;
								float px = (float)x + 0.5f;
								float d, coverage, inside;
								if (px < clipx0 || py < clipy0 || px >= clipx1 || py >= clipy1) continue;
								d = sd_round_box(px - cx, py - cy, hx, hy, radii);
								coverage = 0.5f - d;
								if (coverage <= 0.0f) continue;
								if (coverage > 1.0f) coverage = 1.0f;
								if (in->border_width > 0.0f) {
									inside = 0.5f - (d + in->border_width);
									if (inside < 0.0f) inside = 0.0f; else if (inside > 1.0f) inside = 1.0f;
									c.r = border.r + (c.r - border.r) * inside;
									c.g = border.g + (c.g - border.g) * inside;
									c.b = border.b + (c.b - border.b) * inside;
									c.a = border.a + (c.a - border.a) * inside;
								}
								sw_blend_px(s, &row[x], c.r * coverage, c.g * coverage, c.b * coverage, c.a * coverage);
							}
						}
					}
				}
			}
			return;
		}
	}

	/* Bounding box (from ui.vert). */
	switch (kind) {
		case R_PRIM_RECT:
		case R_PRIM_GLASS:
		case R_PRIM_BLUR:
		case R_PRIM_SHADER:
			bx0 = in->rect[0] - 0.5f; by0 = in->rect[1] - 0.5f;
			bx1 = in->rect[2] + 0.5f; by1 = in->rect[3] + 0.5f;
			break;
		case R_PRIM_SHADOW: {
			float grow = in->border_width + 1.0f;
			bx0 = in->rect[0] - grow; by0 = in->rect[1] - grow;
			bx1 = in->rect[2] + grow; by1 = in->rect[3] + grow;
			break;
		}
		case R_PRIM_LINE: {
			float grow = in->radii[0] * 0.5f + 1.0f;
			bx0 = fminf(in->rect[0], in->rect[2]) - grow;
			by0 = fminf(in->rect[1], in->rect[3]) - grow;
			bx1 = fmaxf(in->rect[0], in->rect[2]) + grow;
			by1 = fmaxf(in->rect[1], in->rect[3]) + grow;
			break;
		}
		case R_PRIM_CURVE: {
			float grow = in->border_width * 0.5f + in->uv[0] + 1.0f;
			bx0 = fminf(fminf(in->rect[0], in->rect[2]), fminf(in->radii[0], in->radii[2])) - grow;
			by0 = fminf(fminf(in->rect[1], in->rect[3]), fminf(in->radii[1], in->radii[3])) - grow;
			bx1 = fmaxf(fmaxf(in->rect[0], in->rect[2]), fmaxf(in->radii[0], in->radii[2])) + grow;
			by1 = fmaxf(fmaxf(in->rect[1], in->rect[3]), fmaxf(in->radii[1], in->radii[3])) + grow;
			break;
		}
		case R_PRIM_TRIANGLE:
			bx0 = fminf(fminf(in->rect[0], in->rect[2]), in->radii[0]) - 1.0f;
			by0 = fminf(fminf(in->rect[1], in->rect[3]), in->radii[1]) - 1.0f;
			bx1 = fmaxf(fmaxf(in->rect[0], in->rect[2]), in->radii[0]) + 1.0f;
			by1 = fmaxf(fmaxf(in->rect[1], in->rect[3]), in->radii[1]) + 1.0f;
			break;
		default:
			bx0 = in->rect[0]; by0 = in->rect[1];
			bx1 = in->rect[2]; by1 = in->rect[3];
			break;
	}
	if (bx0 < clipx0) bx0 = clipx0;
	if (by0 < clipy0) by0 = clipy0;
	if (bx1 > clipx1) bx1 = clipx1;
	if (by1 > clipy1) by1 = clipy1;
	if (bx0 < 0.0f) bx0 = 0.0f;
	if (by0 < 0.0f) by0 = 0.0f;
	if (bx1 > (float)s->width) bx1 = (float)s->width;
	if (by1 > (float)s->height) by1 = (float)s->height;
	ix0 = (int)ceilf(bx0 - 0.5f);
	iy0 = (int)ceilf(by0 - 0.5f);
	ix1 = (int)ceilf(bx1 - 0.5f);
	iy1 = (int)ceilf(by1 - 0.5f);
	if (ix0 < 0) ix0 = 0;
	if (iy0 < 0) iy0 = 0;
	if (ix1 > (int)s->width) ix1 = (int)s->width;
	if (iy1 > (int)s->height) iy1 = (int)s->height;
	if (ix0 >= ix1 || iy0 >= iy1) return;

	for (y = iy0; y < iy1; y++) {
		float py = (float)y + 0.5f;
		uint32_t* row = s->fb + (size_t)y * s->width;
		for (x = ix0; x < ix1; x++) {
			float px = (float)x + 0.5f;
			SwColor c = color;
			float coverage = 1.0f;
			if (px < clipx0 || py < clipy0 || px >= clipx1 || py >= clipy1) continue;
			if (textured) {
				float u = u0 + (u1 - u0) * (px - in->rect[0]) * inv_w;
				float v = v0 + (v1 - v0) * (py - in->rect[1]) * inv_h;
				float texel[4];
				sw_sample(tex, u, v, texel);
				c.r *= texel[0] * texel[3];
				c.g *= texel[1] * texel[3];
				c.b *= texel[2] * texel[3];
				c.a *= texel[3];
			}
			if (kind == R_PRIM_RECT) {
				float d = sd_round_box(px - cx, py - cy, hx, hy, radii);
				coverage = 0.5f - d;
				if (coverage < 0.0f) coverage = 0.0f; else if (coverage > 1.0f) coverage = 1.0f;
				if (in->border_width > 0.0f) {
					float inside = 0.5f - (d + in->border_width);
					if (inside < 0.0f) inside = 0.0f; else if (inside > 1.0f) inside = 1.0f;
					c.r = border.r + (c.r - border.r) * inside;
					c.g = border.g + (c.g - border.g) * inside;
					c.b = border.b + (c.b - border.b) * inside;
					c.a = border.a + (c.a - border.a) * inside;
				}
			} else if (kind == R_PRIM_SHADOW) {
				float d = sd_round_box(px - cx, py - cy, hx, hy, radii);
				float blur = in->border_width > 0.5f ? in->border_width : 0.5f;
				coverage = 1.0f - smoothstepf(-blur, blur, d);
			} else if (kind == R_PRIM_LINE) {
				float d = sd_segment(px, py, in->rect[0], in->rect[1], in->rect[2], in->rect[3]) - in->radii[0] * 0.5f;
				coverage = 0.5f - d;
				if (coverage < 0.0f) coverage = 0.0f; else if (coverage > 1.0f) coverage = 1.0f;
			} else if (kind == R_PRIM_TRIANGLE) {
				float d = sd_triangle(px, py, in->rect[0], in->rect[1], in->rect[2], in->rect[3], in->radii[0], in->radii[1]);
				coverage = 0.5f - d;
				if (coverage < 0.0f) coverage = 0.0f; else if (coverage > 1.0f) coverage = 1.0f;
			} else if (kind == R_PRIM_CURVE) {
				float ax = in->rect[0], ay = in->rect[1];
				float bx = in->radii[0], by = in->radii[1];
				float ccx = in->radii[2], ccy = in->radii[3];
				float ex = in->rect[2], ey = in->rect[3];
				float fromx = ax, fromy = ay;
				float nearest = 1e20f, along = 0.0f;
				int i;
				for (i = 1; i <= 24; i++) {
					float t = (float)i / 24.0f, uu = 1.0f - t;
					float tox = uu * uu * uu * ax + 3.0f * uu * uu * t * bx + 3.0f * uu * t * t * ccx + t * t * t * ex;
					float toy = uu * uu * uu * ay + 3.0f * uu * uu * t * by + 3.0f * uu * t * t * ccy + t * t * t * ey;
					float pax = px - fromx, pay = py - fromy;
					float bax = tox - fromx, bay = toy - fromy;
					float den = bax * bax + bay * bay;
					float h = den > 1e-6f ? (pax * bax + pay * bay) / den : 0.0f;
					float awx, awy, d2;
					if (h < 0.0f) h = 0.0f; else if (h > 1.0f) h = 1.0f;
					awx = pax - bax * h; awy = pay - bay * h;
					d2 = awx * awx + awy * awy;
					if (d2 < nearest) {
						nearest = d2;
						along = ((float)(i - 1) + h) / 24.0f;
					}
					fromx = tox; fromy = toy;
				}
				{
					float d = sqrtf(nearest) - in->border_width * 0.5f;
					float stroke = 0.5f - d;
					float pulse = 0.0f, bright = (float)((in->flags >> 8) & 255u) / 255.0f;
					float halo = 0.0f;
					if (stroke < 0.0f) stroke = 0.0f; else if (stroke > 1.0f) stroke = 1.0f;
					c.r = color.r + (border.r - color.r) * along;
					c.g = color.g + (border.g - color.g) * along;
					c.b = color.b + (border.b - color.b) * along;
					c.a = color.a + (border.a - color.a) * along;
					if (in->uv[3] > 0.0f && bright > 0.0f) {
						float f = along * in->uv[3] - in->uv[2];
						f = f - floorf(f) - 0.5f;
						pulse = expf(-f * f * 80.0f) * bright;
						c.r += (c.a - c.r) * pulse * 0.6f;
						c.g += (c.a - c.g) * pulse * 0.6f;
						c.b += (c.a - c.b) * pulse * 0.6f;
					}
					if (in->uv[0] > 0.0f) {
						halo = 1.0f - smoothstepf(0.0f, in->uv[0], fmaxf(d, 0.0f));
						halo = halo * halo * in->uv[1] * (1.0f + pulse * 0.8f);
					}
					coverage = stroke + (1.0f - stroke) * fminf(halo, 1.0f);
				}
			} else if (kind == R_PRIM_GLASS || kind == R_PRIM_BLUR) {
				float d = sd_round_box(px - cx, py - cy, hx, hy, radii);
				coverage = 0.5f - d;
				if (coverage < 0.0f) coverage = 0.0f; else if (coverage > 1.0f) coverage = 1.0f;
				if (kind == R_PRIM_BLUR && in->border_width > 0.0f) {
					float inside = 0.5f - (d + in->border_width);
					if (inside < 0.0f) inside = 0.0f; else if (inside > 1.0f) inside = 1.0f;
					{
						float br = border.r + c.r * (1.0f - border.a);
						float bg = border.g + c.g * (1.0f - border.a);
						float bb = border.b + c.b * (1.0f - border.a);
						c.r = br + (c.r - br) * inside;
						c.g = bg + (c.g - bg) * inside;
						c.b = bb + (c.b - bb) * inside;
					}
				}
			} else if (kind == R_PRIM_SHADER) {
				float d = sd_round_box(px - cx, py - cy, hx, hy, radii);
				coverage = 0.5f - d;
				if (coverage < 0.0f) coverage = 0.0f; else if (coverage > 1.0f) coverage = 1.0f;
			} else {
				/* GLYPH: plain textured quad. */
				coverage = 1.0f;
			}
			if (coverage <= 0.0f) continue;
			sw_blend_px(s, &row[x], c.r * coverage, c.g * coverage, c.b * coverage, c.a * coverage);
		}
	}
}

/* ------------------------------------------------------------------------- */
/*  Backend vtable                                                           */
/* ------------------------------------------------------------------------- */

static int sw_init(const RBackendInitInfo* info) {
#ifndef _WIN32
	g_display = info ? (Display*)info->native_display : NULL;
#else
	(void)info;
#endif
	return R_TRUE;
}

static void sw_shutdown(void) {
#ifndef _WIN32
	g_display = NULL;
#endif
}

static int sw_create_surface(Rid window, const RNativeWindow* native, Ruint width, Ruint height) {
	SwSurface* s;
	if (!native || !native->window) return R_FALSE;
	s = (SwSurface*)calloc(1, sizeof(*s));
	if (!s) return R_FALSE;
	s->window = window;
#ifdef _WIN32
	s->hwnd = (HWND)native->window;
#else
	if (!native->display) { free(s); return R_FALSE; }
	s->display = (Display*)native->display;
	s->xwindow = (Window)native->window;
	s->gc = XCreateGC(s->display, s->xwindow, 0, NULL);
	if (!s->gc) { free(s); return R_FALSE; }
#endif
	if (!sw_surface_alloc(s, width ? width : 1, height ? height : 1)) {
#ifndef _WIN32
		if (s->gc) XFreeGC(s->display, s->gc);
#endif
		free(s);
		return R_FALSE;
	}
	sw_lock();
	if (g_surface_count == g_surface_cap) {
		size_t cap = g_surface_cap ? g_surface_cap * 2 : 4;
		SwSurface** grown = (SwSurface**)realloc(g_surfaces, cap * sizeof(*grown));
		if (grown) { g_surfaces = grown; g_surface_cap = cap; }
	}
	if (g_surface_count == g_surface_cap) {
		sw_unlock();
		sw_surface_free_buffers(s);
#ifndef _WIN32
		if (s->gc) XFreeGC(s->display, s->gc);
#endif
		free(s);
		return R_FALSE;
	}
	g_surfaces[g_surface_count++] = s;
	sw_unlock();
	return R_TRUE;
}

static void sw_destroy_surface(Rid window) {
	size_t i;
	sw_lock();
	for (i = 0; i < g_surface_count; i++) {
		if (g_surfaces[i] && g_surfaces[i]->window == window) {
			SwSurface* s = g_surfaces[i];
			g_surfaces[i] = g_surfaces[g_surface_count - 1];
			g_surface_count--;
			sw_unlock();
			sw_surface_free_buffers(s);
#ifndef _WIN32
			if (s->gc && s->display) XFreeGC(s->display, s->gc);
#endif
			free(s);
			return;
		}
	}
	sw_unlock();
}

static int sw_create_texture(Rid texture, const RTextureDesc* desc, const void* pixels) {
	size_t size;
	SwTexture t;
	if (!desc || desc->width == 0 || desc->height == 0) return R_FALSE;
	size = (size_t)desc->width * (size_t)desc->height * (desc->format == R_TEXTURE_ALPHA8 ? 1u : 4u);
	memset(&t, 0, sizeof(t));
	t.id = texture;
	t.width = desc->width;
	t.height = desc->height;
	t.format = desc->format;
	t.linear = desc->filter != R_FILTER_NEAREST;
	t.pixels = (uint8_t*)malloc(size);
	if (!t.pixels) return R_FALSE;
	if (pixels) memcpy(t.pixels, pixels, size);
	else memset(t.pixels, 0, size);
	sw_lock();
	if (g_texture_count == g_texture_cap) {
		size_t cap = g_texture_cap ? g_texture_cap * 2 : 4;
		SwTexture* grown = (SwTexture*)realloc(g_textures, cap * sizeof(*grown));
		if (grown) { g_textures = grown; g_texture_cap = cap; }
	}
	if (g_texture_count == g_texture_cap) {
		sw_unlock();
		free(t.pixels);
		return R_FALSE;
	}
	g_textures[g_texture_count++] = t;
	sw_unlock();
	return R_TRUE;
}

static void sw_update_texture(Rid texture, Ruint x, Ruint y, Ruint width, Ruint height, const void* pixels) {
	SwTexture* t;
	Ruint row;
	if (!pixels) return;
	sw_lock();
	t = sw_find_texture(texture);
	if (t && x < t->width && y < t->height) {
		int channels = t->format == R_TEXTURE_ALPHA8 ? 1 : 4;
		if (x + width > t->width) width = t->width - x;
		if (y + height > t->height) height = t->height - y;
		for (row = 0; row < height; row++) {
			memcpy(t->pixels + ((size_t)(y + row) * t->width + x) * (size_t)channels,
				(const uint8_t*)pixels + (size_t)row * width * (size_t)channels,
				(size_t)width * (size_t)channels);
		}
	}
	sw_unlock();
}

static void sw_set_texture_filter(Rid texture, RFilterType filter) {
	SwTexture* t;
	sw_lock();
	t = sw_find_texture(texture);
	if (t) t->linear = filter != R_FILTER_NEAREST;
	sw_unlock();
}

static void sw_destroy_texture(Rid texture) {
	size_t i;
	sw_lock();
	for (i = 0; i < g_texture_count; i++) {
		if (g_textures[i].id == texture) {
			free(g_textures[i].pixels);
			g_textures[i] = g_textures[g_texture_count - 1];
			g_texture_count--;
			break;
		}
	}
	sw_unlock();
}

static void sw_present(SwSurface* s) {
	const uint32_t* src = s->fb;
	if (!src) return;
#ifdef _WIN32
	{
		HDC dc = GetDC(s->hwnd);
		if (dc) {
			GdiFlush();
			BitBlt(dc, 0, 0, (int)s->width, (int)s->height, s->memdc, 0, 0, SRCCOPY);
			ReleaseDC(s->hwnd, dc);
		}
	}
#else
	{
		Ruint x, y;
		XImage* img = s->image;
		if (!img) return;
		if (!s->native_target) {
			for (y = 0; y < s->height; y++) {
				uint32_t* drow = (uint32_t*)(img->data + (size_t)y * img->bytes_per_line);
				const uint32_t* srow = src + (size_t)y * s->width;
				for (x = 0; x < s->width; x++) {
					uint32_t p = srow[x];
					unsigned long r = p & 255u, g = (p >> 8) & 255u, b = (p >> 16) & 255u;
					drow[x] = (uint32_t)(((r << s->rshift) & s->rmask) | ((g << s->gshift) & s->gmask) | ((b << s->bshift) & s->bmask));
				}
			}
		}
		if (s->use_shm) {
			XShmPutImage(s->display, s->xwindow, s->gc, img, 0, 0, 0, 0, s->width, s->height, False);
			XSync(s->display, False);
		} else {
			XPutImage(s->display, s->xwindow, s->gc, img, 0, 0, 0, 0, s->width, s->height);
			XFlush(s->display);
		}
	}
#endif
}

static void sw_render_frame(const RDrawData* data, RCapture* capture) {
	SwSurface* s;
	Ruint i, count;
	uint32_t clear;
	if (!data) return;
	sw_lock();
	s = sw_find_surface(data->window);
	if (s && (s->width != data->framebuffer_width || s->height != data->framebuffer_height)) {
		if (!sw_surface_alloc(s, data->framebuffer_width ? data->framebuffer_width : 1,
			data->framebuffer_height ? data->framebuffer_height : 1)) {
			s = NULL;
		}
	}
	if (!s) {
		sw_unlock();
		return;
	}
	count = data->framebuffer_width * data->framebuffer_height;
	clear = sw_surface_pack(s, (int)(data->clear_color[0] * 255.0f + 0.5f),
		(int)(data->clear_color[1] * 255.0f + 0.5f),
		(int)(data->clear_color[2] * 255.0f + 0.5f),
		(int)(data->clear_color[3] * 255.0f + 0.5f));
	for (i = 0; i < count; i++) s->fb[i] = clear;
	for (i = 0; i < data->command_count; i++) {
		const RDrawCommand* cmd = &data->commands[i];
		Ruint j;
		const SwTexture* tex = NULL;
		if (cmd->type == R_DRAW_CALLBACK) {
			if (cmd->callback) {
				RViewportDrawInfo info;
				memset(&info, 0, sizeof(info));
				info.backend = R_BACKEND_CUSTOM;
				info.viewport = cmd->viewport;
				info.window = data->window;
				info.x = cmd->rect[0]; info.y = cmd->rect[1]; info.width = cmd->rect[2]; info.height = cmd->rect[3];
				info.clip_x = cmd->clip[0]; info.clip_y = cmd->clip[1]; info.clip_width = cmd->clip[2]; info.clip_height = cmd->clip[3];
				info.framebuffer_width = (int)data->framebuffer_width;
				info.framebuffer_height = (int)data->framebuffer_height;
				info.frame_index = data->frame_index;
				cmd->callback(&info, cmd->user_data);
			}
			continue;
		}
		if (cmd->type == R_DRAW_BACKDROP || cmd->type == R_DRAW_ERASE) continue;
		if (cmd->texture != R_INVALID_ID) tex = sw_find_texture(cmd->texture);
		for (j = 0; j < cmd->instance_count; j++) {
			const RDrawInstance* in = &data->instances[cmd->first_instance + j];
			sw_draw_instance(s, in, tex);
		}
	}
	if (capture) {
		size_t bytes = (size_t)s->width * s->height * 4;
		capture->width = (int)s->width;
		capture->height = (int)s->height;
		capture->pixels = bytes ? Rpixels_alloc(bytes) : NULL;
		if (capture->pixels) {
			if (s->fast_bgrx) {
				size_t i, count = (size_t)s->width * s->height;
				for (i = 0; i < count; i++) {
					uint32_t p = s->fb[i];
					capture->pixels[i * 4 + 0] = (uint8_t)((p >> 16) & 255u);
					capture->pixels[i * 4 + 1] = (uint8_t)((p >> 8) & 255u);
					capture->pixels[i * 4 + 2] = (uint8_t)(p & 255u);
					capture->pixels[i * 4 + 3] = 255;
				}
			} else {
				memcpy(capture->pixels, s->fb, bytes);
			}
		}
	}
	sw_present(s);
	sw_unlock();
}

static void sw_wait_idle(void) {
}

static const RBackendVTable g_sw_vtable = {
	"raven-editor-software",
	sw_init,
	sw_shutdown,
	sw_create_surface,
	sw_destroy_surface,
	sw_create_texture,
	sw_update_texture,
	sw_set_texture_filter,
	sw_destroy_texture,
	sw_render_frame,
	sw_wait_idle,
	NULL,
	NULL
};

int sw_backend_available(void) {
	return 1;
}

void sw_backend_register(void) {
	Rbackend_register(&g_sw_vtable);
}

