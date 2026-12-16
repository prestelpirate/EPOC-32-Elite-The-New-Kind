/* Platform services used by the game layer (implemented in nk_main.c on top of epoc/nkwin.h) */
#ifndef NKPLAT_H
#define NKPLAT_H

int  nkp_window_open (const unsigned char *palette768);   /* 0 ok */
void nkp_window_close (void);
void nkp_present (const unsigned char *frame, int w, int h, int view_off);
void nkp_frame_wait (void);                                /* wait for the next game tick (speed_cap ms) */
void nkp_data_path (char *buf, int len, const char *name); /* <exe dir>/data/<name> */
void nkp_user_path (char *buf, int len, const char *name);  /* <exe dir>/<name> (saves, cfg) */
void nkp_error (const char *msg);
void nkp_idle (void);                                      /* sleep a little while waiting for a key */

#endif
