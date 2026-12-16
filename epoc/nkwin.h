/* C interface between the game graphics layer (src/nk_*.c) and the EPOC32
 * window-server front end (epoc/epocwin.cpp). */
#ifndef NKWIN_H
#define NKWIN_H
#ifdef __cplusplus
extern "C" {
#endif

/* Window-server scan codes the game cares about (EStdKey*, e32keys.h) are used
 * directly: letters/digits use their uppercase ASCII value. */
#define NKS_BACKSPACE 0x01
#define NKS_TAB       0x02
#define NKS_ENTER     0x03
#define NKS_ESCAPE    0x04
#define NKS_SPACE     0x05
#define NKS_HOME      0x08
#define NKS_END       0x09
#define NKS_PGUP      0x0a
#define NKS_PGDN      0x0b
#define NKS_DELETE    0x0d
#define NKS_LEFT      0x0e
#define NKS_RIGHT     0x0f
#define NKS_UP        0x10
#define NKS_DOWN      0x11
#define NKS_LSHIFT    0x12
#define NKS_RSHIFT    0x13
#define NKS_LCTRL     0x16
#define NKS_RCTRL     0x17
#define NKS_LFUNC     0x18
#define NKS_RFUNC     0x19
#define NKS_F1        0x60   /* F1..F12 = 0x60..0x6b */
#define NKS_COMMA     0x79
#define NKS_STOP      0x7a
#define NKS_SLASH     0x7b
#define NKS_MENU      0x94
#define NKS_MAX       256

/* A key event: scan code, 1 = down, 0 = up, plus the character the OS produced
 * for a press (0 if none) and the modifier bits. */
struct nkw_key { int scan; int down; int ch; unsigned mods; };

int  nkw_open(int *w, int *h);            /* window + off-screen/primary surface; 0 ok, -1 fail */
void nkw_close(void);
void nkw_palette(const unsigned char *rgb768);   /* set the 256-entry palette */
void nkw_set_frame_size(int w, int h, int dx, int dy);  /* off-screen bitmap size and its screen position */
void nkw_set_view_offset(int off);          /* first frame row shown (crop when the frame is taller than the screen) */
/* Copy an 8-bit indexed frame (w x h, stride bytes/row) to the window with its
 * top-left at (dx,dy) in screen pixels. */
void nkw_present(const unsigned char *frame, int stride, int w, int h, int dx, int dy);
void nkw_clear_screen(int index);          /* fill whole window with a palette index */
int  nkw_pump(void);                       /* drain window-server events; returns number processed */
int  nkw_next_key(struct nkw_key *k);      /* pop a queued key event, 0 if none */
int  nkw_scan_down(int scan);              /* held state from the down/up stream */
void nkw_clear_keys(void);                 /* drop queued events and forget held keys */
void nkw_sleep_ms(int ms);
unsigned int nkw_ms(void);                 /* monotonic millisecond counter */
void nkw_exe_dir(char *buf, int len);      /* e.g. "D:/System/Apps/NewKind/" */
void nkw_fatal(const char *msg);           /* show a message on the window and wait for a key */
void nkw_beep(int hz, int ms);             /* square tone (RDevSound-free: User::Beep) */

#ifdef __cplusplus
}
#endif
#endif
