/*
 * Elite - The New Kind, EPOC32 port.
 *
 * Software graphics layer: replaces the Allegro based alg_gfx.c.
 * Everything is drawn into an 8-bit indexed frame (nk_frame, 512 x 514, the same
 * layout as the Allegro build: 385 view rows then the 129 row scanner) and
 * copied to the window once per frame by nk_present().
 *
 * Line, circle, triangle and polygon rasterisers are written from scratch
 * (integer only).  The anti-aliased line and circle code is by T.Harte,
 * taken from the original alg_gfx.c, with Allegro's fixed type replaced by int.
 */

#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#include "config.h"
#include "gfx.h"
#include "elite.h"
#include "nk_gfx.h"
#include "nkplat.h"

unsigned char nk_frame[NK_W * NK_H] __attribute__ ((aligned (4)));   /* word-aligned: nkw_present copies 4 pixels at a time */
int nk_xor_mode = 0;

static unsigned char palette[768];
static unsigned char scanner_img[512 * 129];
static int scanner_w = 512, scanner_h = 129;

/* clip rectangle, inclusive */
static int clip_tx = 0, clip_ty = 0, clip_bx = NK_W - 1, clip_by = NK_H - 1;

/* ---------------------------------------------------------------- assets */

struct sprite { int w, h; unsigned char *px; };
static struct sprite sprites[9];

struct glyph1 { unsigned char w; unsigned short rows[16]; };
static struct glyph1 font1[96];
struct glyph2 { unsigned char w, h; const unsigned char *px; };
static struct glyph2 font2[96];
static unsigned char *font2_data = 0;

static unsigned char *load_file (const char *name, long *len)
{
	char path[300];
	FILE *fp;
	long n;
	unsigned char *buf;

	nkp_data_path (path, sizeof (path), name);
	fp = fopen (path, "rb");
	if (fp == NULL)
		return NULL;
	fseek (fp, 0, SEEK_END);
	n = ftell (fp);
	fseek (fp, 0, SEEK_SET);
	buf = (unsigned char *) malloc (n + 1);
	if (buf == NULL || (long) fread (buf, 1, n, fp) != n)
	{
		fclose (fp);
		free (buf);
		return NULL;
	}
	fclose (fp);
	*len = n;
	return buf;
}

static int load_assets (void)
{
	long n;
	unsigned char *b, *p;
	int i;

	b = load_file ("nk.pal", &n);
	if (b == NULL || n != 768) { nkp_error ("Missing data/nk.pal"); return 1; }
	memcpy (palette, b, 768);
	free (b);

	b = load_file ("scanner.raw", &n);
	if (b == NULL || n != 512 * 129) { nkp_error ("Missing data/scanner.raw"); return 1; }
	memcpy (scanner_img, b, n);
	free (b);

	b = load_file ("nk.spr", &n);
	if (b == NULL) { nkp_error ("Missing data/nk.spr"); return 1; }
	p = b;
	for (i = 0; i < 9; i++)
	{
		sprites[i].w = p[0] | (p[1] << 8);
		sprites[i].h = p[2] | (p[3] << 8);
		p += 4;
		sprites[i].px = (unsigned char *) malloc (sprites[i].w * sprites[i].h);
		memcpy (sprites[i].px, p, sprites[i].w * sprites[i].h);
		p += sprites[i].w * sprites[i].h;
	}
	free (b);

	b = load_file ("font1.fnt", &n);
	if (b == NULL) { nkp_error ("Missing data/font1.fnt"); return 1; }
	p = b;
	for (i = 0; i < 96; i++)
	{
		int r;
		font1[i].w = p[0];
		p += 2;
		for (r = 0; r < 16; r++, p += 2)
			font1[i].rows[r] = (p[0] << 8) | p[1];
	}
	free (b);

	font2_data = load_file ("font2.fnt", &n);
	if (font2_data == NULL) { nkp_error ("Missing data/font2.fnt"); return 1; }
	p = font2_data;
	for (i = 0; i < 96; i++)
	{
		font2[i].w = p[0];
		font2[i].h = p[1];
		font2[i].px = p + 2;
		p += 2 + p[0] * p[1];
	}
	return 0;
}

/* ---------------------------------------------------------------- startup */

int gfx_graphics_startup (void)
{
	if (load_assets ())
		return 1;

	if (nkp_window_open (palette))
		return 1;

	memset (nk_frame, 0, sizeof (nk_frame));
	memcpy (nk_frame + 385 * NK_W, scanner_img, 512 * 129);
	gfx_draw_line (0, 0, 0, 384);
	gfx_draw_line (0, 0, 511, 0);
	gfx_draw_line (511, 0, 511, 384);
	return 0;
}

void gfx_graphics_shutdown (void)
{
	int i;
	for (i = 0; i < 9; i++)
		free (sprites[i].px);
	free (font2_data);
	nkp_window_close ();
}

/* Present the frame, then wait for the frame timer (the Allegro build did
 * the same with a timer interrupt every speed_cap milliseconds). */
void gfx_update_screen (void)
{
	nkp_frame_wait ();
	nk_present ();
}

void gfx_acquire_screen (void) { }
void gfx_release_screen (void) { }

void nk_clip_reset (void)
{
	clip_tx = 0; clip_ty = 0; clip_bx = NK_W - 1; clip_by = NK_H - 1;
}

void gfx_set_clip_region (int tx, int ty, int bx, int by)
{
	if (tx < 0) tx = 0;
	if (ty < 0) ty = 0;
	if (bx > NK_W - 1) bx = NK_W - 1;
	if (by > NK_H - 1) by = NK_H - 1;
	clip_tx = tx; clip_ty = ty; clip_bx = bx; clip_by = by;
}

/* ---------------------------------------------------------------- primitives */

#define PUTPIX(x,y,c) do { \
	if ((x) >= clip_tx && (x) <= clip_bx && (y) >= clip_ty && (y) <= clip_by) { \
		unsigned char *p_ = &nk_frame[(y) * NK_W + (x)]; \
		if (nk_xor_mode) *p_ ^= (unsigned char)(c); else *p_ = (unsigned char)(c); } } while (0)

/* fast unclipped plot used by the planet renderer: no clip, no xor */
void gfx_fast_plot_pixel (int x, int y, int col)
{
	if ((unsigned) x < NK_W && (unsigned) y < NK_H)
		nk_frame[y * NK_W + x] = (unsigned char) col;
}

void gfx_plot_pixel (int x, int y, int col)
{
	PUTPIX (x, y, col);
}

static void hline (int x1, int y, int x2, int col)
{
	int x;
	unsigned char *p;

	if (x1 > x2) { x = x1; x1 = x2; x2 = x; }
	if (y < clip_ty || y > clip_by || x2 < clip_tx || x1 > clip_bx)
		return;
	if (x1 < clip_tx) x1 = clip_tx;
	if (x2 > clip_bx) x2 = clip_bx;
	p = &nk_frame[y * NK_W + x1];
	if (nk_xor_mode)
		for (x = x1; x <= x2; x++) *p++ ^= (unsigned char) col;
	else
		memset (p, col, x2 - x1 + 1);
}

static void vline (int x, int y1, int y2, int col)
{
	int y;
	unsigned char *p;

	if (y1 > y2) { y = y1; y1 = y2; y2 = y; }
	if (x < clip_tx || x > clip_bx || y2 < clip_ty || y1 > clip_by)
		return;
	if (y1 < clip_ty) y1 = clip_ty;
	if (y2 > clip_by) y2 = clip_by;
	p = &nk_frame[y1 * NK_W + x];
	for (y = y1; y <= y2; y++, p += NK_W)
	{
		if (nk_xor_mode) *p ^= (unsigned char) col; else *p = (unsigned char) col;
	}
}

static void line (int x1, int y1, int x2, int y2, int col)
{
	int dx, dy, sx, sy, err, e2;

	if (y1 == y2) { hline (x1, y1, x2, col); return; }
	if (x1 == x2) { vline (x1, y1, y2, col); return; }

	/* trivially outside the clip rect */
	if ((x1 < clip_tx && x2 < clip_tx) || (x1 > clip_bx && x2 > clip_bx) ||
		(y1 < clip_ty && y2 < clip_ty) || (y1 > clip_by && y2 > clip_by))
		return;

	dx = abs (x2 - x1); sx = x1 < x2 ? 1 : -1;
	dy = -abs (y2 - y1); sy = y1 < y2 ? 1 : -1;
	err = dx + dy;
	for (;;)
	{
		PUTPIX (x1, y1, col);
		if (x1 == x2 && y1 == y2) break;
		e2 = 2 * err;
		if (e2 >= dy) { err += dy; x1 += sx; }
		if (e2 <= dx) { err += dx; y1 += sy; }
	}
}

/* ---------------------------------------------------------------- anti-aliased (T.Harte) */

#define AA_BITS 3
#define AA_AND  7
#define AA_BASE 235

#define FIX_ONE 65536
#define fx_trunc(x) ((x) & ~65535)
#define fx_frac(x) ((x) & 65535)
#define fx_invfrac(x) (65535 - fx_frac(x))
#define aa_plot(x,y,c) PUTPIX ((x), (y), (c) + AA_BASE)

/* 16.16 multiply and divide without 64-bit division (EPOC has no libgcc __divdi3).
 * Coordinates are below 2^11 in 16.16, so the 32-bit pre-shift in fx_div never overflows
 * for the ratios drawn here (|a| < |b| * 1 in the steep/shallow split, or dy/dx <= 1). */
static int fx_mul (int a, int b)
{
	return (int) (((long long) a * (long long) b) >> 16);
}

static int fx_div (int a, int b)
{
	/* a / b in 16.16 where |a| <= |b| (the caller picks the major axis), so the result is
	 * in [-1, 1].  Do it as (a << 8) / (b >> 8) with rounding when b is large enough,
	 * otherwise the exact long division on magnitudes. */
	int neg = 0;
	unsigned int ua, ub, q, r;
	int i;

	if (b == 0)
		return 0;
	if (a < 0) { ua = -a; neg ^= 1; } else ua = a;
	if (b < 0) { ub = -b; neg ^= 1; } else ub = b;
	q = 0; r = 0;
	/* binary long division producing 16 fractional bits */
	q = ua / ub;
	r = ua % ub;
	q <<= 16;
	for (i = 15; i >= 0; i--)
	{
		r <<= 1;
		if (r >= ub) { r -= ub; q |= (1u << i); }
	}
	return neg ? -(int) q : (int) q;
}

static void aa_circle (int cx, int cy, int radius_fixed)
{
	int x, y, s, sx, sy;
	int radius = radius_fixed >> (16 - AA_BITS);

	x = radius;
	s = -radius;
	y = 0;

	while (y <= x)
	{
		sx = cx + (x >> AA_BITS); sy = cy + (y >> AA_BITS);
		aa_plot (sx, sy, AA_AND - (x & AA_AND));
		aa_plot (sx + 1, sy, x & AA_AND);
		sy = cy - (y >> AA_BITS);
		aa_plot (sx, sy, AA_AND - (x & AA_AND));
		aa_plot (sx + 1, sy, x & AA_AND);
		sx = cx - (x >> AA_BITS);
		aa_plot (sx, sy, AA_AND - (x & AA_AND));
		aa_plot (sx - 1, sy, x & AA_AND);
		sy = cy + (y >> AA_BITS);
		aa_plot (sx, sy, AA_AND - (x & AA_AND));
		aa_plot (sx - 1, sy, x & AA_AND);

		sx = cx + (y >> AA_BITS); sy = cy + (x >> AA_BITS);
		aa_plot (sx, sy, AA_AND - (x & AA_AND));
		aa_plot (sx, sy + 1, x & AA_AND);
		sy = cy - (x >> AA_BITS);
		aa_plot (sx, sy, AA_AND - (x & AA_AND));
		aa_plot (sx, sy - 1, x & AA_AND);
		sx = cx - (y >> AA_BITS);
		aa_plot (sx, sy, AA_AND - (x & AA_AND));
		aa_plot (sx, sy - 1, x & AA_AND);
		sy = cy + (x >> AA_BITS);
		aa_plot (sx, sy, AA_AND - (x & AA_AND));
		aa_plot (sx, sy + 1, x & AA_AND);

		s += AA_AND + 1 + (y << (AA_BITS + 1)) + ((1 << (AA_BITS + 2)) - 2);
		y += AA_AND + 1;

		while (s >= 0)
		{
			s -= (x << 1) + 2;
			x--;
		}
	}
}

static void aa_line (int x1, int y1, int x2, int y2)   /* 16.16 coordinates */
{
	int grad, xd, yd;
	int xgap, ygap, xend, yend, xf, yf;
	int brightness1, brightness2, swap;
	int x, y, ix1, ix2, iy1, iy2;

	xd = x2 - x1;
	yd = y2 - y1;

	if (abs (xd) > abs (yd))
	{
		if (x1 > x2)
		{
			swap = x1; x1 = x2; x2 = swap;
			swap = y1; y1 = y2; y2 = swap;
			xd = -xd;
			yd = -yd;
		}
		grad = fx_div (yd, xd);

		xend = fx_trunc (x1 + 32768);
		yend = y1 + fx_mul (grad, xend - x1);
		xgap = fx_invfrac (x1 + 32768);
		ix1 = xend >> 16;
		iy1 = yend >> 16;
		brightness1 = fx_mul (fx_invfrac (yend), xgap);
		brightness2 = fx_mul (fx_frac (yend), xgap);
		aa_plot (ix1, iy1, brightness1 >> (16 - AA_BITS));
		aa_plot (ix1, iy1 + 1, brightness2 >> (16 - AA_BITS));
		yf = yend + grad;

		xend = fx_trunc (x2 + 32768);
		yend = y2 + fx_mul (grad, xend - x2);
		xgap = fx_invfrac (x2 - 32768);
		ix2 = xend >> 16;
		iy2 = yend >> 16;
		brightness1 = fx_mul (fx_invfrac (yend), xgap);
		brightness2 = fx_mul (fx_frac (yend), xgap);
		aa_plot (ix2, iy2, brightness1 >> (16 - AA_BITS));
		aa_plot (ix2, iy2 + 1, brightness2 >> (16 - AA_BITS));

		for (x = ix1 + 1; x <= ix2 - 1; x++)
		{
			brightness1 = fx_invfrac (yf);
			brightness2 = fx_frac (yf);
			aa_plot (x, (yf >> 16), brightness1 >> (16 - AA_BITS));
			aa_plot (x, 1 + (yf >> 16), brightness2 >> (16 - AA_BITS));
			yf += grad;
		}
	}
	else
	{
		if (y1 > y2)
		{
			swap = x1; x1 = x2; x2 = swap;
			swap = y1; y1 = y2; y2 = swap;
			xd = -xd;
			yd = -yd;
		}
		grad = fx_div (xd, yd);

		yend = fx_trunc (y1 + 32768);
		xend = x1 + fx_mul (grad, yend - y1);
		ygap = fx_invfrac (y1 + 32768);
		iy1 = yend >> 16;
		ix1 = xend >> 16;
		brightness1 = fx_mul (fx_invfrac (xend), ygap);
		brightness2 = fx_mul (fx_frac (xend), ygap);
		aa_plot (ix1, iy1, brightness1 >> (16 - AA_BITS));
		aa_plot (ix1 + 1, iy1, brightness2 >> (16 - AA_BITS));
		xf = xend + grad;

		yend = fx_trunc (y2 + 32768);
		xend = x2 + fx_mul (grad, yend - y2);
		ygap = fx_invfrac (y2 - 32768);
		ix2 = xend >> 16;
		iy2 = yend >> 16;
		brightness1 = fx_mul (fx_invfrac (xend), ygap);
		brightness2 = fx_mul (fx_frac (xend), ygap);
		aa_plot (ix2, iy2, brightness1 >> (16 - AA_BITS));
		aa_plot (ix2 + 1, iy2, brightness2 >> (16 - AA_BITS));

		for (y = iy1 + 1; y <= iy2 - 1; y++)
		{
			brightness1 = fx_invfrac (xf);
			brightness2 = fx_frac (xf);
			aa_plot ((xf >> 16), y, brightness1 >> (16 - AA_BITS));
			aa_plot (1 + (xf >> 16), y, brightness2 >> (16 - AA_BITS));
			xf += grad;
		}
	}
}

/* ---------------------------------------------------------------- circles */

static void circle (int cx, int cy, int r, int col)
{
	int x = r, y = 0, err = 1 - r;

	if (r < 0)
		return;
	while (x >= y)
	{
		PUTPIX (cx + x, cy + y, col); PUTPIX (cx - x, cy + y, col);
		PUTPIX (cx + x, cy - y, col); PUTPIX (cx - x, cy - y, col);
		PUTPIX (cx + y, cy + x, col); PUTPIX (cx - y, cy + x, col);
		PUTPIX (cx + y, cy - x, col); PUTPIX (cx - y, cy - x, col);
		y++;
		if (err < 0)
			err += 2 * y + 1;
		else
		{
			x--;
			err += 2 * (y - x) + 1;
		}
	}
}

static void circlefill (int cx, int cy, int r, int col)
{
	int x = r, y = 0, err = 1 - r;

	if (r < 0)
		return;
	while (x >= y)
	{
		hline (cx - x, cy + y, cx + x, col);
		if (y) hline (cx - x, cy - y, cx + x, col);
		if (x != y)
		{
			hline (cx - y, cy + x, cx + y, col);
			hline (cx - y, cy - x, cx + y, col);
		}
		y++;
		if (err < 0)
			err += 2 * y + 1;
		else
		{
			x--;
			err += 2 * (y - x) + 1;
		}
	}
}

void gfx_draw_filled_circle (int cx, int cy, int radius, int circle_colour)
{
	circlefill (cx, cy, radius, circle_colour);
}

void gfx_draw_circle (int cx, int cy, int radius, int circle_colour)
{
	if (anti_alias_gfx && (circle_colour == GFX_COL_WHITE))
		aa_circle (cx, cy, radius << 16);
	else
		circle (cx, cy, radius, circle_colour);
}

/* ---------------------------------------------------------------- lines */

void gfx_draw_line (int x1, int y1, int x2, int y2)
{
	if (y1 == y2) { hline (x1, y1, x2, GFX_COL_WHITE); return; }
	if (x1 == x2) { vline (x1, y1, y2, GFX_COL_WHITE); return; }

	if (anti_alias_gfx)
		aa_line (x1 << 16, y1 << 16, x2 << 16, y2 << 16);
	else
		line (x1, y1, x2, y2, GFX_COL_WHITE);
}

void gfx_draw_colour_line (int x1, int y1, int x2, int y2, int line_colour)
{
	if (y1 == y2) { hline (x1, y1, x2, line_colour); return; }
	if (x1 == x2) { vline (x1, y1, y2, line_colour); return; }

	if (anti_alias_gfx && (line_colour == GFX_COL_WHITE))
		aa_line (x1 << 16, y1 << 16, x2 << 16, y2 << 16);
	else
		line (x1, y1, x2, y2, line_colour);
}

/* ---------------------------------------------------------------- polygons */

#define MAXV 16

/* Scanline polygon fill, even-odd rule, integer edge walking, clipped to the clip rect. */
static void polyfill (int n, const int *pts, int col)
{
	int ymin, ymax, y, i, j, cnt, t;
	int xs[MAXV];

	if (n < 3)
		return;
	if (n > MAXV) n = MAXV;

	ymin = ymax = pts[1];
	for (i = 1; i < n; i++)
	{
		if (pts[2 * i + 1] < ymin) ymin = pts[2 * i + 1];
		if (pts[2 * i + 1] > ymax) ymax = pts[2 * i + 1];
	}
	if (ymin < clip_ty) ymin = clip_ty;
	if (ymax > clip_by) ymax = clip_by;

	for (y = ymin; y <= ymax; y++)
	{
		cnt = 0;
		for (i = 0, j = n - 1; i < n; j = i++)
		{
			int x1 = pts[2 * j], y1 = pts[2 * j + 1];
			int x2 = pts[2 * i], y2 = pts[2 * i + 1];
			if (y1 == y2)
				continue;
			if (y1 > y2) { t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }
			if (y < y1 || y >= y2)
				continue;
			/* x on the edge at scanline y, rounded */
			xs[cnt++] = x1 + ((2 * (x2 - x1) * (y - y1) + (y2 - y1)) / (2 * (y2 - y1)));
		}
		/* insertion sort */
		for (i = 1; i < cnt; i++)
		{
			t = xs[i];
			for (j = i - 1; j >= 0 && xs[j] > t; j--) xs[j + 1] = xs[j];
			xs[j + 1] = t;
		}
		for (i = 0; i + 1 < cnt; i += 2)
			hline (xs[i], y, xs[i + 1], col);
	}
	/* outline so thin faces and the lowest scanline still show (Allegro includes the bottom edge) */
	for (i = 0, j = n - 1; i < n; j = i++)
		line (pts[2 * j], pts[2 * j + 1], pts[2 * i], pts[2 * i + 1], col);
}

void gfx_draw_triangle (int x1, int y1, int x2, int y2, int x3, int y3, int col)
{
	int p[6];
	p[0] = x1; p[1] = y1; p[2] = x2; p[3] = y2; p[4] = x3; p[5] = y3;
	polyfill (3, p, col);
}

void gfx_polygon (int num_points, int *poly_list, int face_colour)
{
	polyfill (num_points, poly_list, face_colour);
}

void gfx_draw_rectangle (int tx, int ty, int bx, int by, int col)
{
	int y;
	for (y = ty; y <= by; y++)
		hline (tx, y, bx, col);
}

void gfx_clear_display (void)
{
	int y;
	for (y = 1; y <= 383; y++)
		memset (&nk_frame[y * NK_W + 1], GFX_COL_BLACK, 510);
}

void gfx_clear_text_area (void)
{
	int y;
	for (y = 340; y <= 383; y++)
		memset (&nk_frame[y * NK_W + 1], GFX_COL_BLACK, 510);
}

void gfx_clear_area (int tx, int ty, int bx, int by)
{
	gfx_draw_rectangle (tx, ty, bx, by, GFX_COL_BLACK);
}

/* ---------------------------------------------------------------- text */

/* ELITE_1: proportional bitmap font, 16 rows high, drawn in colour col, transparent background */
static void text1 (int x, int y, const char *s, int col)
{
	for (; *s; s++)
	{
		int c = (unsigned char) *s - 32;
		if (c < 0 || c > 95) c = 0;
		{
			const struct glyph1 *g = &font1[c];
			int r, b;
			for (r = 0; r < 16; r++)
			{
				unsigned bits = g->rows[r];
				if (!bits) continue;
				for (b = 0; b < g->w && b < 16; b++)
					if (bits & (0x8000 >> b))
						PUTPIX (x + b, y + r, col);
			}
			x += g->w;
		}
	}
}

int nk_text_width (const char *s)
{
	int w = 0;
	for (; *s; s++)
	{
		int c = (unsigned char) *s - 32;
		if (c < 0 || c > 95) c = 0;
		w += font1[c].w;
	}
	return w;
}

/* ELITE_2: 8-bit colour glyphs (the big title font): index 0 transparent */
static int text2_width (const char *s)
{
	int w = 0;
	for (; *s; s++)
	{
		int c = (unsigned char) *s - 32;
		if (c < 0 || c > 95) c = 0;
		w += font2[c].w;
	}
	return w;
}

static void text2 (int x, int y, const char *s)
{
	for (; *s; s++)
	{
		int c = (unsigned char) *s - 32;
		int gx, gy;
		if (c < 0 || c > 95) c = 0;
		for (gy = 0; gy < font2[c].h; gy++)
			for (gx = 0; gx < font2[c].w; gx++)
			{
				int v = font2[c].px[gy * font2[c].w + gx];
				if (v) PUTPIX (x + gx, y + gy, v);
			}
		x += font2[c].w;
	}
}

void gfx_display_text (int x, int y, char *txt)
{
	text1 (x, y, txt, GFX_COL_WHITE);
}

void gfx_display_colour_text (int x, int y, char *txt, int col)
{
	text1 (x, y, txt, col);
}

void gfx_display_centre_text (int y, char *str, int psize, int col)
{
	if (psize == 140)
	{
		int w = text2_width (str);
		text2 (256 - w / 2, y, str);
	}
	else
	{
		int w = nk_text_width (str);
		text1 (256 - w / 2, y, str, col);
	}
}

void gfx_display_pretty_text (int tx, int ty, int bx, int by, char *txt)
{
	char strbuf[100];
	char *str;
	char *bptr;
	int len;
	int pos;
	int maxlen;

	maxlen = (bx - tx) / 8;

	str = txt;
	len = strlen (txt);

	while (len > 0)
	{
		pos = maxlen;
		if (pos > len)
			pos = len;

		while ((str[pos] != ' ') && (str[pos] != ',') &&
			   (str[pos] != '.') && (str[pos] != '\0'))
		{
			pos--;
		}

		len = len - pos - 1;

		for (bptr = strbuf; pos >= 0; pos--)
			*bptr++ = *str++;

		*bptr = '\0';

		text1 (tx, ty, strbuf, GFX_COL_WHITE);
		ty += 8 * GFX_SCALE;
	}
}

/* ---------------------------------------------------------------- scanner and sprites */

void gfx_draw_scanner (void)
{
	/* blit scanner bitmap (opaque) to y = 385, no clipping needed: scanner is 512 x 129 */
	memcpy (nk_frame + 385 * NK_W, scanner_img, 512 * 129);
}

void gfx_draw_sprite (int sprite_no, int x, int y)
{
	int idx, w, h, sx, sy;
	const struct sprite *s;

	switch (sprite_no)
	{
		case IMG_GREEN_DOT:      idx = 0; break;
		case IMG_RED_DOT:        idx = 1; break;
		case IMG_BIG_S:          idx = 2; break;
		case IMG_ELITE_TXT:      idx = 3; break;
		case IMG_BIG_E:          idx = 4; break;
		case IMG_BLAKE:          idx = 5; break;
		case IMG_MISSILE_GREEN:  idx = 6; break;
		case IMG_MISSILE_YELLOW: idx = 7; break;
		case IMG_MISSILE_RED:    idx = 8; break;
		default: return;
	}
	s = &sprites[idx];
	w = s->w; h = s->h;
	if (x == -1)
		x = ((256 * GFX_SCALE) - w) / 2;

	for (sy = 0; sy < h; sy++)
		for (sx = 0; sx < w; sx++)
		{
			int v = s->px[sy * w + sx];
			if (v) { int px = x + sx, py = y + sy; PUTPIX (px, py, v); }
		}
}

/* ---------------------------------------------------------------- depth sorted polygon queue (from alg_gfx.c) */

#define MAX_POLYS	100

static int start_poly;
static int total_polys;

struct poly_data
{
	int z;
	int no_points;
	int face_colour;
	int point_list[16];
	int next;
};

static struct poly_data poly_chain[MAX_POLYS];

void gfx_start_render (void)
{
	start_poly = 0;
	total_polys = 0;
}

void gfx_render_polygon (int num_points, int *point_list, int face_colour, int zavg)
{
	int i;
	int x;
	int nx;

	if (total_polys == MAX_POLYS)
		return;

	x = total_polys;
	total_polys++;

	poly_chain[x].no_points = num_points;
	poly_chain[x].face_colour = face_colour;
	poly_chain[x].z = zavg;
	poly_chain[x].next = -1;

	for (i = 0; i < 16; i++)
		poly_chain[x].point_list[i] = point_list[i];

	if (x == 0)
		return;

	if (zavg > poly_chain[start_poly].z)
	{
		poly_chain[x].next = start_poly;
		start_poly = x;
		return;
	}

	for (i = start_poly; poly_chain[i].next != -1; i = poly_chain[i].next)
	{
		nx = poly_chain[i].next;

		if (zavg > poly_chain[nx].z)
		{
			poly_chain[i].next = x;
			poly_chain[x].next = nx;
			return;
		}
	}

	poly_chain[i].next = x;
}

void gfx_render_line (int x1, int y1, int x2, int y2, int dist, int col)
{
	int point_list[4];

	point_list[0] = x1;
	point_list[1] = y1;
	point_list[2] = x2;
	point_list[3] = y2;

	gfx_render_polygon (2, point_list, col, dist);
}

void gfx_finish_render (void)
{
	int num_points;
	int *pl;
	int i;
	int col;

	if (total_polys == 0)
		return;

	for (i = start_poly; i != -1; i = poly_chain[i].next)
	{
		num_points = poly_chain[i].no_points;
		pl = poly_chain[i].point_list;
		col = poly_chain[i].face_colour;

		if (num_points == 2)
		{
			gfx_draw_colour_line (pl[0], pl[1], pl[2], pl[3], col);
			continue;
		}

		gfx_polygon (num_points, pl, col);
	}
}

/* ---------------------------------------------------------------- present */

/*
 * The Allegro build drew 512 x 514 (385 rows of view + 129 rows of scanner).
 * The Series 7 screen is 640 x 480, so 34 rows must go.  In the cockpit views
 * the first 34 rows of the view (the top of the sky, holding only the view
 * name and the hyperspace counter) are cut off, so the whole scanner stays
 * visible.  Docked screens draw nothing below row 383, so they start at row 0
 * and the title bar stays.
 */
#define COCKPIT_CUT_DEFAULT 34
int nk_screen_h = 480;      /* set by nkp_window_open from the real window server screen size */
int nk_screen_w = 640;

static int view_off = 0;
void nk_set_view_offset (int dy) { view_off = dy; }
int  nk_get_view_offset (void) { return view_off; }

void nk_present (void)
{
	int cockpit = !docked &&
		(current_screen == SCR_FRONT_VIEW || current_screen == SCR_REAR_VIEW ||
		 current_screen == SCR_LEFT_VIEW || current_screen == SCR_RIGHT_VIEW ||
		 current_screen == SCR_BREAK_PATTERN || current_screen == SCR_ESCAPE_POD ||
		 current_screen == SCR_GAME_OVER);
	/* Crop from the real screen height: show the bottom nk_screen_h rows in the cockpit (so the scanner is whole),
	 * the top rows when docked; a screen as tall as the frame needs no crop. */
	{
		int excess = NK_H - nk_screen_h;
		if (excess < 0) excess = 0;
		view_off = cockpit ? excess : 0;
	}
	nkp_present (nk_frame, NK_W, NK_H, view_off);
}
