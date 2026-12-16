/*
 * Elite - The New Kind, EPOC32 port: keyboard.
 *
 * Replaces the Allegro keyboard.c.  The game calls kbd_poll_keyboard() once per
 * frame and reads the kbd_*_pressed flags, as the Allegro version did with key[].
 *
 * Two input styles, as in the original:
 *
 *  - Flight (level triggered): flags are true while the key is held, taken from
 *    the window server's key down/up events.  Roll, dive, climb, fire, speed
 *    work while held.
 *
 *  - Menus (edge triggered): on the docked market / equip / options / settings
 *    screens, and for text entry, the original blocks in readkey() once per
 *    loop so that one key press = one action.  kbd_read_key() keeps that
 *    contract: it waits for the next key event, then the poll that follows
 *    sees only the keys that went DOWN since the last poll.  (Blocking here is
 *    fine: nothing animates on those screens.)
 *
 * Series 7 has no function key row.  F1..F12 are reached with the number row
 * (1 2 3 4 5 6 7 8 9 0 - =) and, when the OS delivers them, the F-key scan
 * codes (Fn + number row).
 *
 * "?" (or the Menu key) asks for the on-screen key help (nk_help_requested).
 */

#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "keyboard.h"
#include "nkplat.h"
#include "nkwin.h"

int kbd_F1_pressed;
int kbd_F2_pressed;
int kbd_F3_pressed;
int kbd_F4_pressed;
int kbd_F5_pressed;
int kbd_F6_pressed;
int kbd_F7_pressed;
int kbd_F8_pressed;
int kbd_F9_pressed;
int kbd_F10_pressed;
int kbd_F11_pressed;
int kbd_F12_pressed;
int kbd_y_pressed;
int kbd_n_pressed;
int kbd_fire_pressed;
int kbd_ecm_pressed;
int kbd_energy_bomb_pressed;
int kbd_hyperspace_pressed;
int kbd_ctrl_pressed;
int kbd_jump_pressed;
int kbd_escape_pressed;
int kbd_dock_pressed;
int kbd_d_pressed;
int kbd_origin_pressed;
int kbd_find_pressed;
int kbd_fire_missile_pressed;
int kbd_target_missile_pressed;
int kbd_unarm_missile_pressed;
int kbd_pause_pressed;
int kbd_resume_pressed;
int kbd_inc_speed_pressed;
int kbd_dec_speed_pressed;
int kbd_up_pressed;
int kbd_down_pressed;
int kbd_left_pressed;
int kbd_right_pressed;
int kbd_enter_pressed;
int kbd_backspace_pressed;
int kbd_space_pressed;

int nk_help_requested = 0;
extern int nk_quit_requested;

/* scan codes (letters and digits use their uppercase ASCII value) */
#define SC(c) ((int)(c))
#define NKS_MINUS 0x82
#define NKS_EQUALS 0x83

static unsigned char edge[NKS_MAX];     /* went down since the last poll */
static int edge_mode = 0;               /* 1: poll reports edges, not held state */

int kbd_keyboard_startup (void)
{
	nkw_clear_keys ();
	memset (edge, 0, sizeof (edge));
	return 0;
}

int kbd_keyboard_shutdown (void)
{
	return 0;
}

/* Pull events from the window server, track down-edges and the help request. */
static void absorb (void)
{
	struct nkw_key k;

	nkw_pump ();
	while (nkw_next_key (&k))
	{
		if (k.scan == -1)
		{
			if (k.ch == '?')
				nk_help_requested = 1;
			if (k.ch == 17)                     /* Ctrl+Q */
				nk_quit_requested = 1;
			continue;
		}
		if (k.down)
		{
			if (k.scan >= 0 && k.scan < NKS_MAX)
				edge[k.scan] = 1;
			if (k.scan == NKS_MENU)
				nk_help_requested = 1;
		}
	}
}

/* "pressed" for one logical key: held (flight) or went down (menu mode) */
static int on (int sc)
{
	if (sc < 0 || sc >= NKS_MAX)
		return 0;
	return edge_mode ? edge[sc] : nkw_scan_down (sc);
}

void kbd_poll_keyboard (void)
{
	absorb ();

	kbd_F1_pressed  = on (NKS_F1 + 0)  || on (SC('1'));
	kbd_F2_pressed  = on (NKS_F1 + 1)  || on (SC('2'));
	kbd_F3_pressed  = on (NKS_F1 + 2)  || on (SC('3'));
	kbd_F4_pressed  = on (NKS_F1 + 3)  || on (SC('4'));
	kbd_F5_pressed  = on (NKS_F1 + 4)  || on (SC('5'));
	kbd_F6_pressed  = on (NKS_F1 + 5)  || on (SC('6'));
	kbd_F7_pressed  = on (NKS_F1 + 6)  || on (SC('7'));
	kbd_F8_pressed  = on (NKS_F1 + 7)  || on (SC('8'));
	kbd_F9_pressed  = on (NKS_F1 + 8)  || on (SC('9'));
	kbd_F10_pressed = on (NKS_F1 + 9)  || on (SC('0'));
	kbd_F11_pressed = on (NKS_F1 + 10) || on (NKS_MINUS);
	kbd_F12_pressed = on (NKS_F1 + 11) || on (NKS_EQUALS);

	kbd_y_pressed = on (SC('Y'));
	kbd_n_pressed = on (SC('N'));

	kbd_fire_pressed = on (SC('A'));
	kbd_ecm_pressed = on (SC('E'));
	kbd_energy_bomb_pressed = on (NKS_TAB);
	kbd_hyperspace_pressed = on (SC('H'));
	kbd_ctrl_pressed = nkw_scan_down (NKS_LCTRL) || nkw_scan_down (NKS_RCTRL);
	kbd_jump_pressed = on (SC('J'));
	kbd_escape_pressed = on (NKS_ESCAPE);

	kbd_dock_pressed = on (SC('C'));
	kbd_d_pressed = on (SC('D'));
	kbd_origin_pressed = on (SC('O'));
	kbd_find_pressed = on (SC('F'));

	kbd_fire_missile_pressed = on (SC('M'));
	kbd_target_missile_pressed = on (SC('T'));
	kbd_unarm_missile_pressed = on (SC('U'));

	kbd_pause_pressed = on (SC('P'));
	kbd_resume_pressed = on (SC('R'));

	kbd_inc_speed_pressed = on (NKS_SPACE);
	kbd_dec_speed_pressed = on (NKS_SLASH);

	kbd_up_pressed = on (SC('S')) || on (NKS_UP);
	kbd_down_pressed = on (SC('X')) || on (NKS_DOWN);
	kbd_left_pressed = on (NKS_COMMA) || on (NKS_LEFT);
	kbd_right_pressed = on (NKS_STOP) || on (NKS_RIGHT);

	kbd_enter_pressed = on (NKS_ENTER);
	kbd_backspace_pressed = on (NKS_BACKSPACE);
	kbd_space_pressed = on (NKS_SPACE);

	/* Edges are consumed by the poll; the next kbd_read_key() decides the mode again. */
	memset (edge, 0, sizeof (edge));
	edge_mode = 0;
}

/*
 * Wait for the next key, like Allegro's readkey().
 *  - sets edge_mode so the poll that follows sees exactly this key press;
 *  - returns the character the key produced, or 0 for Enter / Backspace /
 *    non-character keys (kbd_enter_pressed / kbd_backspace_pressed are set).
 */
int kbd_read_key (void)
{
	struct nkw_key k;

	kbd_enter_pressed = 0;
	kbd_backspace_pressed = 0;

	for (;;)
	{
		nkw_pump ();
		while (nkw_next_key (&k))
		{
			if (k.scan == -1)
			{
				if (k.ch == '?')
				{
					nk_help_requested = 1;
					return 0;
				}
				if (k.ch == 17)                 /* Ctrl+Q */
				{
					nk_quit_requested = 1;
					return 0;
				}
				if (k.ch == 13 || k.ch == 10)
				{
					kbd_enter_pressed = 1;
					edge_mode = 1;
					edge[NKS_ENTER] = 1;
					return 0;
				}
				if (k.ch == 8 || k.ch == 127)
				{
					kbd_backspace_pressed = 1;
					edge_mode = 1;
					edge[NKS_BACKSPACE] = 1;
					return 0;
				}
				if (k.ch > 0 && k.ch < 256)
				{
					edge_mode = 1;
					if (isalnum (k.ch) || k.ch == ' ')
						edge[(int) toupper (k.ch)] = 1;
					return k.ch;
				}
				continue;
			}
			if (k.down)
			{
				/* keys without a character: arrows, F keys, Tab, Esc */
				if (k.scan >= 0 && k.scan < NKS_MAX)
					edge[k.scan] = 1;
				edge_mode = 1;
				if (k.scan == NKS_MENU)
					nk_help_requested = 1;
				return 0;
			}
		}
		nkp_idle ();
	}
}

void kbd_clear_key_buffer (void)
{
	struct nkw_key k;
	nkw_pump ();
	while (nkw_next_key (&k))
		;
	memset (edge, 0, sizeof (edge));
}
