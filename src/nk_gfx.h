/* Port-private graphics/platform interface shared by nk_gfx.c, nk_main.c, nk_kbd.c */
#ifndef NK_GFX_H
#define NK_GFX_H

#define NK_W 512            /* game frame size (Allegro build used 512 x 514 on 800x600) */
#define NK_H 514            /* 385 view rows + 129 scanner rows */

extern unsigned char nk_frame[NK_W * NK_H];   /* the 8-bit off-screen frame */
extern int nk_xor_mode;                        /* 1 = line drawing XORs the pixel (cross-hairs) */

/* Draw text on the frame with the ELITE_1 font (white by default) */
int  nk_text_width (const char *s);
void nk_clip_reset (void);
void nk_present (void);                        /* copy frame to the window */
void nk_set_view_offset (int dy);              /* first frame row shown on screen */
int  nk_get_view_offset (void);
extern int nk_screen_w, nk_screen_h;          /* the real screen size, from the window server */
#endif
