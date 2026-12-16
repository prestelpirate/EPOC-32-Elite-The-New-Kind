/*
 * Elite - The New Kind, EPOC32 port: main program.
 *
 * This is alg_main.c with the Allegro specifics replaced:
 *   - E32Main -> main(); the window, bitmap and key handling live in epoc/epocwin.cpp
 *   - the Allegro interrupt timer is replaced by a millisecond tick: a frame is
 *     presented no sooner than speed_cap ms after the previous one
 *     (nkp_frame_wait), so the game speed setting keeps its meaning
 *   - the file picker is replaced by a small commander list / name entry screen
 *   - a key help screen (press ? or Menu)
 *
 * The game logic, key handling table and flight loop are the original's.
 */

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <time.h>
#include <stdlib.h>

#include "config.h"
#include "gfx.h"
#include "main.h"
#include "vector.h"
#include "elite.h"
#include "docked.h"
#include "intro.h"
#include "shipdata.h"
#include "shipface.h"
#include "space.h"
#include "sound.h"
#include "threed.h"
#include "swat.h"
#include "random.h"
#include "options.h"
#include "stars.h"
#include "missions.h"
#include "pilot.h"
#include "file.h"
#include "keyboard.h"
#include "nk_gfx.h"
#include "nkplat.h"
#include "nkwin.h"
#include "nksnd.h"

int old_cross_x, old_cross_y;
int cross_timer;

int draw_lasers;
int mcount;
int message_count;
char message_string[80];
int rolling;
int climbing;
int game_paused;
int have_joystick;

int find_input;
char find_name[20];

extern int nk_help_requested;
int nk_quit_requested = 0;

/* ================================================================ platform */

static char exe_dir[260];
static unsigned int last_frame_ms;

void nkp_data_path (char *buf, int len, const char *name)
{
	snprintf (buf, len, "%sdata/%s", exe_dir, name);
}

void nkp_user_path (char *buf, int len, const char *name)
{
	snprintf (buf, len, "%s%s", exe_dir, name);
}

void nkp_error (const char *msg)
{
	nkw_fatal (msg);
}

void nkp_idle (void)
{
	nks_pump ();                      /* keep the music flowing while a screen waits for a key */
	nkw_sleep_ms (20);
}

int nkp_window_open (const unsigned char *palette768)
{
	int w, h;

	if (nkw_open (&w, &h))
		return 1;
	nk_screen_w = w;
	nk_screen_h = h;
	nkw_palette (palette768);
	nkw_set_frame_size (NK_W, NK_H, (w - NK_W) / 2, 0);
	last_frame_ms = nkw_ms ();
	return 0;
}

void nkp_window_close (void)
{
	nkw_close ();
}

void nkp_present (const unsigned char *frame, int w, int h, int view_off)
{
	nkw_set_view_offset (view_off);
	nkw_present (frame, w, w, h, (nk_screen_w - w) / 2, 0);
}

/*
 * Frame pacing: the Allegro version waited on a timer that ticked every
 * speed_cap milliseconds, so one game frame took at least speed_cap ms.  Here
 * the same minimum is enforced from the millisecond clock.  The wait polls the
 * window server so key events and redraw requests are answered meanwhile.
 */
void nkp_frame_wait (void)
{
	unsigned int now;

	nkw_pump ();
	nks_pump ();                          /* top up the sound queue once per frame; never waits */
	for (;;)
	{
		now = nkw_ms ();
		if ((int) (now - last_frame_ms) >= speed_cap)
			break;
		nkw_sleep_ms (2);
		nkw_pump ();
	}
	last_frame_ms = now;
}

/* ================================================================ help screen */

static const char *help_lines[] =
{
	"ELITE - THE NEW KIND   KEYS",
	"",
	"1 Launch/Front view   2 Rear view   3 Left view",
	"4 Right view/Equip ship   5 Galactic chart",
	"6 Short range chart",
	"7 Planet data  8 Market  9 Commander status  0 Inventory",
	"- (minus) Options / save / load / quit",
	"(Fn+number keys also act as F1 to F11)",
	"",
	"A fire   S dive   X climb   , roll left   . roll right",
	"Space faster   / slower   Arrows also steer",
	"M fire missile   T target missile   U disarm missile",
	"E ECM   Tab energy bomb   H hyperspace",
	"Ctrl+H galactic hyperspace",
	"J warp jump   C docking computer   D off",
	"Esc escape pod",
	"P pause   R resume",
	"",
	"Charts: arrows move cross-hairs   F find planet",
	"        O home   D distance",
	"Market: Up/Down select, Right buy, Left sell",
	"Equip, Options, Settings: Up/Down, Enter",
	"Intro: Y load commander, N new, Space",
	"",
	"? or Menu: this help     Ctrl+Q: quit",
	"Press any key to go back.",
	0
};

static void show_help (void)
{
	static unsigned char saved[NK_W * NK_H];   /* static: far too big for the 128 KB EPOC stack */
	int i, y;
	struct nkw_key k;

	memcpy (saved, nk_frame, sizeof (saved));
	nk_xor_mode = 0;
	gfx_set_clip_region (0, 0, NK_W - 1, NK_H - 1);
	gfx_draw_rectangle (0, 0, NK_W - 1, NK_H - 1, GFX_COL_BLACK);
	y = 8;
	for (i = 0; help_lines[i]; i++)
	{
		if (i == 0)
			gfx_display_colour_text (16, y, (char *) help_lines[i], GFX_COL_GOLD);
		else
			gfx_display_text (16, y, (char *) help_lines[i]);
		y += 17;
	}
	nk_set_view_offset (0);
	nkp_present (nk_frame, NK_W, NK_H, 0);

	nkw_clear_keys ();
	for (;;)
	{
		nkw_pump ();
		if (nkw_next_key (&k) && k.down)
			break;
		nks_pump ();
		nkw_sleep_ms (30);
	}
	nkw_clear_keys ();
	memcpy (nk_frame, saved, sizeof (saved));
	nk_help_requested = 0;
	last_frame_ms = nkw_ms ();
}

/* ================================================================ commander files */

/* File names: <exe dir>/<name>.nkc.  Commander names are letters and digits. */

#define MAX_CMDR_FILES 24

static int list_commanders (char names[][32], int max)
{
	/* The EPOC C library has no directory API worth relying on; the list is kept in
	 * commanders.lst (one name per line) next to the saves. */
	char path[300], line[64];
	FILE *fp;
	int n = 0, i;

	nkp_user_path (path, sizeof (path), "commanders.lst");
	fp = fopen (path, "r");
	if (fp == NULL)
		return 0;
	while (n < max && fgets (line, sizeof (line), fp))
	{
		for (i = 0; line[i] && line[i] != '\n' && line[i] != '\r' && i < 31; i++)
			names[n][i] = line[i];
		names[n][i] = 0;
		if (i > 0)
			n++;
	}
	fclose (fp);
	return n;
}

static void remember_commander (const char *name)
{
	char names[MAX_CMDR_FILES][32];
	char path[300];
	FILE *fp;
	int n, i;

	n = list_commanders (names, MAX_CMDR_FILES);
	for (i = 0; i < n; i++)
		if (strcmp (names[i], name) == 0)
			return;
	if (n == MAX_CMDR_FILES)
		return;
	nkp_user_path (path, sizeof (path), "commanders.lst");
	fp = fopen (path, "a");
	if (fp == NULL)
		return;
	fprintf (fp, "%s\n", name);
	fclose (fp);
}

static void commander_path (char *buf, int len, const char *name)
{
	char file[64];
	snprintf (file, sizeof (file), "%s.nkc", name);
	nkp_user_path (buf, len, file);
}

static void draw_picker_title (const char *title)
{
	gfx_set_clip_region (1, 1, 510, 383);
	gfx_clear_display ();
	gfx_display_centre_text (10, (char *) title, 140, GFX_COL_GOLD);
	gfx_draw_line (0, 36, 511, 36);
}

/* Text entry on the game screen. Returns 1 for Enter, 0 for Esc. */
static int enter_name (const char *prompt, char *name, int maxlen)
{
	char str[80];
	int len = (int) strlen (name);
	struct nkw_key k;

	for (;;)
	{
		gfx_clear_area (1, 300, 510, 383);
		sprintf (str, "%s %s_", prompt, name);
		gfx_display_text (32, 300, str);
		gfx_display_text (32, 340, "Enter: accept     Esc: cancel     Backspace: delete");
		gfx_update_screen ();

		nkw_clear_keys ();
		for (;;)
		{
			nkw_pump ();
			if (nkw_next_key (&k))
			{
				if (k.scan == -1)
				{
					if (k.ch == 13 || k.ch == 10)
					{
						if (len > 0)
							return 1;
					}
					else if (k.ch == 27)
						return 0;
					else if (k.ch == 8 || k.ch == 127)
					{
						if (len > 0)
							name[--len] = 0;
						break;
					}
					else if (isalnum (k.ch) && len < maxlen)
					{
						name[len++] = (char) toupper (k.ch);
						name[len] = 0;
						break;
					}
				}
				else if (k.down && k.scan == NKS_ESCAPE)
					return 0;
			}
			else
				nks_pump ();
				nkw_sleep_ms (20);
		}
	}
}

/*
 * Replacement for Allegro's file_select().
 * Save: asks for a commander name (default: the current commander), writes <name>.nkc.
 * Load: lists the known commanders, Up/Down + Enter.
 * Returns 1 and fills path, or 0 if cancelled.
 */
int gfx_request_file (char *title, char *path, char *ext)
{
	static char name[32];
	char names[MAX_CMDR_FILES][32];
	int is_save = (strncmp (title, "Save", 4) == 0);
	(void) ext;

	if (is_save)
	{
		int i;
		/* default name: current commander */
		strncpy (name, cmdr.name, 31);
		name[31] = 0;
		for (i = 0; name[i]; i++)
			if (!isalnum ((unsigned char) name[i])) { name[i] = 0; break; }
		draw_picker_title ("SAVE COMMANDER");
		if (!enter_name ("Commander name:", name, 16))
			return 0;
		draw_picker_title ("SAVE COMMANDER");      /* wipe the entry prompt */
		commander_path (path, 255, name);
		remember_commander (name);
		return 1;
	}
	else
	{
		int n = list_commanders (names, MAX_CMDR_FILES);
		int sel = 0, i, y;
		struct nkw_key k;

		/* always offer the built-in default commander when no save exists */
		if (n == 0)
		{
			draw_picker_title ("LOAD COMMANDER");
			gfx_display_centre_text (170, "No saved commanders found.", 120, GFX_COL_WHITE);
			gfx_display_centre_text (200, "Press any key.", 120, GFX_COL_WHITE);
			gfx_update_screen ();
			nkw_clear_keys ();
			for (;;)
			{
				nkw_pump ();
				if (nkw_next_key (&k) && k.down)
					break;
				nks_pump ();
		nkw_sleep_ms (30);
			}
			return 0;
		}

		for (;;)
		{
			draw_picker_title ("LOAD COMMANDER");
			y = 60;
			for (i = 0; i < n; i++, y += 24)
			{
				if (i == sel)
					gfx_draw_rectangle (60, y - 2, 450, y + 18, GFX_COL_DARK_RED);
				gfx_display_text (80, y, names[i]);
			}
			gfx_display_centre_text (352, "Up/Down select   Enter load   Esc cancel", 120, GFX_COL_WHITE);
			gfx_update_screen ();

			nkw_clear_keys ();
			for (;;)
			{
				nkw_pump ();
				if (nkw_next_key (&k) && k.down)
				{
					if (k.scan == NKS_UP && sel > 0) { sel--; break; }
					if (k.scan == NKS_DOWN && sel < n - 1) { sel++; break; }
					if (k.scan == NKS_ESCAPE) return 0;
					if (k.scan == NKS_ENTER)
					{
						commander_path (path, 255, names[sel]);
						return 1;
					}
				}
				else
					nks_pump ();
				nkw_sleep_ms (20);
			}
		}
	}
}

/* ================================================================ original game loop */

/*
 * Initialise the game parameters.
 */

void initialise_game(void)
{
	set_rand_seed ((int) time(NULL));
	current_screen = SCR_INTRO_ONE;

	restore_saved_commander();

	flight_speed = 1;
	flight_roll = 0;
	flight_climb = 0;
	docked = 1;
	front_shield = 255;
	aft_shield = 255;
	energy = 255;
	draw_lasers = 0;
	mcount = 0;
	hyper_ready = 0;
	detonate_bomb = 0;
	find_input = 0;
	witchspace = 0;
	game_paused = 0;
	auto_pilot = 0;

	create_new_stars();
	clear_universe();

	cross_x = -1;
	cross_y = -1;
	cross_timer = 0;


	myship.max_speed = 40;		/* 0.27 Light Mach */
	myship.max_roll = 31;
	myship.max_climb = 8;		/* CF 8 */
	myship.max_fuel = 70;		/* 7.0 Light Years */
}


void finish_game (void)
{
	finish = 1;
	game_over = 1;
}


/*
 * Move the planet chart cross hairs to specified position.
 */

void move_cross (int dx, int dy)
{
	cross_timer = 5;

	if (current_screen == SCR_SHORT_RANGE)
	{
		cross_x += (dx * 4);
		cross_y += (dy * 4);
		return;
	}

	if (current_screen == SCR_GALACTIC_CHART)
	{
		cross_x += (dx * 2);
		cross_y += (dy * 2);

		if (cross_x < 1)
			cross_x = 1;

		if (cross_x > 510)
			cross_x = 510;

		if (cross_y < 37)
			cross_y = 37;

		if (cross_y > 293)
			cross_y = 293;
	}
}


/*
 * Draw the cross hairs at the specified position.
 */

void draw_cross (int cx, int cy)
{
	if (current_screen == SCR_SHORT_RANGE)
	{
		gfx_set_clip_region (1, 37, 510, 339);
		nk_xor_mode = 1;
		gfx_draw_colour_line (cx - 16, cy, cx + 16, cy, GFX_COL_RED);
		gfx_draw_colour_line (cx, cy - 16, cx, cy + 16, GFX_COL_RED);
		nk_xor_mode = 0;
		gfx_set_clip_region (1, 1, 510, 383);
		return;
	}

	if (current_screen == SCR_GALACTIC_CHART)
	{
		gfx_set_clip_region (1, 37, 510, 293);
		nk_xor_mode = 1;
		gfx_draw_colour_line (cx - 8, cy, cx + 8, cy, GFX_COL_RED);
		gfx_draw_colour_line (cx, cy - 8, cx, cy + 8, GFX_COL_RED);
		nk_xor_mode = 0;
		gfx_set_clip_region (1, 1, 510, 383);
	}
}


void draw_laser_sights(void)
{
	int laser = 0;
	int x1,y1,x2,y2;

	switch (current_screen)
	{
		case SCR_FRONT_VIEW:
			gfx_display_centre_text (32, "Front View", 120, GFX_COL_WHITE);
			laser = cmdr.front_laser;
			break;

		case SCR_REAR_VIEW:
			gfx_display_centre_text (32, "Rear View", 120, GFX_COL_WHITE);
			laser = cmdr.rear_laser;
			break;

		case SCR_LEFT_VIEW:
			gfx_display_centre_text (32, "Left View", 120, GFX_COL_WHITE);
			laser = cmdr.left_laser;
			break;

		case SCR_RIGHT_VIEW:
			gfx_display_centre_text (32, "Right View", 120, GFX_COL_WHITE);
			laser = cmdr.right_laser;
			break;
	}


	if (laser)
	{
		x1 = 128 * GFX_SCALE;
		y1 = (96-8) * GFX_SCALE;
		y2 = (96-16) * GFX_SCALE;

		gfx_draw_colour_line (x1-1, y1, x1-1, y2, GFX_COL_GREY_1);
		gfx_draw_colour_line (x1, y1, x1, y2, GFX_COL_WHITE);
		gfx_draw_colour_line (x1+1, y1, x1+1, y2, GFX_COL_GREY_1);

		y1 = (96+8) * GFX_SCALE;
		y2 = (96+16) * GFX_SCALE;

		gfx_draw_colour_line (x1-1, y1, x1-1, y2, GFX_COL_GREY_1);
		gfx_draw_colour_line (x1, y1, x1, y2, GFX_COL_WHITE);
		gfx_draw_colour_line (x1+1, y1, x1+1, y2, GFX_COL_GREY_1);

		x1 = (128-8) * GFX_SCALE;
		y1 = 96 * GFX_SCALE;
		x2 = (128-16) * GFX_SCALE;

		gfx_draw_colour_line (x1, y1-1, x2, y1-1, GFX_COL_GREY_1);
		gfx_draw_colour_line (x1, y1, x2, y1, GFX_COL_WHITE);
		gfx_draw_colour_line (x1, y1+1, x2, y1+1, GFX_COL_GREY_1);

		x1 = (128+8) * GFX_SCALE;
		x2 = (128+16) * GFX_SCALE;

		gfx_draw_colour_line (x1, y1-1, x2, y1-1, GFX_COL_GREY_1);
		gfx_draw_colour_line (x1, y1, x2, y1, GFX_COL_WHITE);
		gfx_draw_colour_line (x1, y1+1, x2, y1+1, GFX_COL_GREY_1);
	}
}


void arrow_right (void)
{
	switch (current_screen)
	{
		case SCR_MARKET_PRICES:
			buy_stock();
			break;

		case SCR_SETTINGS:
			select_right_setting();
			break;

		case SCR_SHORT_RANGE:
		case SCR_GALACTIC_CHART:
			move_cross(1, 0);
			break;

		case SCR_FRONT_VIEW:
		case SCR_REAR_VIEW:
		case SCR_RIGHT_VIEW:
		case SCR_LEFT_VIEW:
			if (flight_roll > 0)
				flight_roll = 0;
			else
			{
				decrease_flight_roll();
				decrease_flight_roll();
				rolling = 1;
			}
			break;
	}
}


void arrow_left (void)
{
	switch (current_screen)
	{
		case SCR_MARKET_PRICES:
			sell_stock();
			break;

		case SCR_SETTINGS:
			select_left_setting();
			break;

		case SCR_SHORT_RANGE:
		case SCR_GALACTIC_CHART:
			move_cross (-1, 0);
			break;

		case SCR_FRONT_VIEW:
		case SCR_REAR_VIEW:
		case SCR_RIGHT_VIEW:
		case SCR_LEFT_VIEW:
			if (flight_roll < 0)
				flight_roll = 0;
			else
			{
				increase_flight_roll();
				increase_flight_roll();
				rolling = 1;
			}
			break;
	}
}


void arrow_up (void)
{
	switch (current_screen)
	{
		case SCR_MARKET_PRICES:
			select_previous_stock();
			break;

		case SCR_EQUIP_SHIP:
			select_previous_equip();
			break;

		case SCR_OPTIONS:
			select_previous_option();
			break;

		case SCR_SETTINGS:
			select_up_setting();
			break;

		case SCR_SHORT_RANGE:
		case SCR_GALACTIC_CHART:
			move_cross (0, -1);
			break;

		case SCR_FRONT_VIEW:
		case SCR_REAR_VIEW:
		case SCR_RIGHT_VIEW:
		case SCR_LEFT_VIEW:
			if (flight_climb > 0)
				flight_climb = 0;
			else
			{
				decrease_flight_climb();
			}
			climbing = 1;
			break;
	}
}



void arrow_down (void)
{
	switch (current_screen)
	{
		case SCR_MARKET_PRICES:
			select_next_stock();
			break;

		case SCR_EQUIP_SHIP:
			select_next_equip();
			break;

		case SCR_OPTIONS:
			select_next_option();
			break;

		case SCR_SETTINGS:
			select_down_setting();
			break;

		case SCR_SHORT_RANGE:
		case SCR_GALACTIC_CHART:
			move_cross (0, 1);
			break;

		case SCR_FRONT_VIEW:
		case SCR_REAR_VIEW:
		case SCR_RIGHT_VIEW:
		case SCR_LEFT_VIEW:
			if (flight_climb < 0)
				flight_climb = 0;
			else
			{
				increase_flight_climb();
			}
			climbing = 1;
			break;

	}
}


void return_pressed (void)
{
	switch (current_screen)
	{
		case SCR_EQUIP_SHIP:
			buy_equip();
			break;

		case SCR_OPTIONS:
			do_option();
			break;

		case SCR_SETTINGS:
			toggle_setting();
			break;
	}
}


void y_pressed (void)
{
	switch (current_screen)
	{
		case SCR_QUIT:
			finish_game();
			break;
	}
}


void n_pressed (void)
{
	switch (current_screen)
	{
		case SCR_QUIT:
			if (docked)
				display_commander_status();
			else
				current_screen = SCR_FRONT_VIEW;
			break;
	}
}


void d_pressed (void)
{
	switch (current_screen)
	{
		case SCR_GALACTIC_CHART:
		case SCR_SHORT_RANGE:
			show_distance_to_planet();
			break;

		case SCR_FRONT_VIEW:
		case SCR_REAR_VIEW:
		case SCR_RIGHT_VIEW:
		case SCR_LEFT_VIEW:
			if (auto_pilot)
				disengage_auto_pilot();
			break;
	}
}


void f_pressed (void)
{
	if ((current_screen == SCR_GALACTIC_CHART) ||
		(current_screen == SCR_SHORT_RANGE))
	{
		find_input = 1;
		*find_name = '\0';
		gfx_clear_text_area();
		gfx_display_text (16, 340, "Planet Name?");
	}
}


void add_find_char (int letter)
{
	char str[40];

	if (strlen (find_name) == 16)
		return;

	str[0] = toupper (letter);
	str[1] = '\0';
	strcat (find_name, str);

	sprintf (str, "Planet Name? %s", find_name);
	gfx_clear_text_area ();
	gfx_display_text(16, 340, str);
}


void delete_find_char (void)
{
	char str[40];
	int len;

	len = strlen (find_name);
	if (len == 0)
		return;

	find_name[len - 1] = '\0';

	sprintf (str, "Planet Name? %s", find_name);
	gfx_clear_text_area();
	gfx_display_text(16, 340, str);
}

void o_pressed()
{
	switch (current_screen)
	{
		case SCR_GALACTIC_CHART:
		case SCR_SHORT_RANGE:
    		move_cursor_to_origin();
			break;
	}
}


void auto_dock (void)
{
	struct univ_object ship;

	ship.location.x = 0;
	ship.location.y = 0;
	ship.location.z = 0;

	set_init_matrix (ship.rotmat);
	ship.rotmat[2].z = 1;
	ship.rotmat[0].x = -1;
	ship.type = -96;
	ship.velocity = flight_speed;
	ship.acceleration = 0;
	ship.bravery = 0;
	ship.rotz = 0;
	ship.rotx = 0;

	auto_pilot_ship (&ship);

	if (ship.velocity > 22)
		flight_speed = 22;
	else
		flight_speed = ship.velocity;

	if (ship.acceleration > 0)
	{
		flight_speed++;
		if (flight_speed > 22)
			flight_speed = 22;
	}

	if (ship.acceleration < 0)
	{
		flight_speed--;
		if (flight_speed < 1)
			flight_speed = 1;
	}

	if (ship.rotx == 0)
		flight_climb = 0;

	if (ship.rotx < 0)
	{
		increase_flight_climb();

		if (ship.rotx < -1)
			increase_flight_climb();
	}

	if (ship.rotx > 0)
	{
		decrease_flight_climb();

		if (ship.rotx > 1)
			decrease_flight_climb();
	}

	if (ship.rotz == 127)
		flight_roll = -14;
	else
	{
		if (ship.rotz == 0)
			flight_roll = 0;

		if (ship.rotz > 0)
		{
			increase_flight_roll();

			if (ship.rotz > 1)
				increase_flight_roll();
		}

		if (ship.rotz < 0)
		{
			decrease_flight_roll();

			if (ship.rotz < -1)
				decrease_flight_roll();
		}
	}
}


void run_escape_sequence (void)
{
	int i;
	int newship;
	Matrix rotmat;

	current_screen = SCR_ESCAPE_POD;

	flight_speed = 1;
	flight_roll = 0;
	flight_climb = 0;

	set_init_matrix (rotmat);
	rotmat[2].z = 1.0;

	newship = add_new_ship (SHIP_COBRA3, 0, 0, 200, rotmat, -127, -127);
	universe[newship].velocity = 7;
	snd_play_sample (SND_LAUNCH);

	for (i = 0; i < 90; i++)
	{
		if (i == 40)
		{
			universe[newship].flags |= FLG_DEAD;
			snd_play_sample (SND_EXPLODE);
		}

		gfx_set_clip_region (1, 1, 510, 383);
		gfx_clear_display();
		update_starfield();
		update_universe();

		universe[newship].location.x = 0;
		universe[newship].location.y = 0;
		universe[newship].location.z += 2;

		gfx_display_centre_text (358, "Escape pod launched - Ship auto-destuct initiated.", 120, GFX_COL_WHITE);

		update_console();
		gfx_update_screen();
	}


	while ((ship_count[SHIP_CORIOLIS] == 0) &&
		   (ship_count[SHIP_DODEC] == 0))
	{
		auto_dock();

		if ((abs(flight_roll) < 3) && (abs(flight_climb) < 3))
		{
			for (i = 0; i < MAX_UNIV_OBJECTS; i++)
			{
				if (universe[i].type != 0)
					universe[i].location.z -= 1500;
			}

		}

		warp_stars = 1;
		gfx_set_clip_region (1, 1, 510, 383);
		gfx_clear_display();
		update_starfield();
		update_universe();
		update_console();
		gfx_update_screen();
	}

	abandon_ship();
}


void handle_flight_keys (void)
{
    int keyasc;

	if (docked &&
	    ((current_screen == SCR_MARKET_PRICES) ||
		 (current_screen == SCR_OPTIONS) ||
		 (current_screen == SCR_SETTINGS) ||
		 (current_screen == SCR_EQUIP_SHIP)))
		kbd_read_key();

	kbd_poll_keyboard();

	if (nk_help_requested)
	{
		show_help ();
		return;
	}

	if (game_paused)
	{
		if (kbd_resume_pressed)
			game_paused = 0;
		return;
	}

	if (kbd_F1_pressed)
	{
		find_input = 0;

		if (docked)
			launch_player();
		else
		{
			if (current_screen != SCR_FRONT_VIEW)
			{
				current_screen = SCR_FRONT_VIEW;
				flip_stars();
			}
		}
	}

	if (kbd_F2_pressed)
	{
		find_input = 0;

		if (!docked)
		{
			if (current_screen != SCR_REAR_VIEW)
			{
				current_screen = SCR_REAR_VIEW;
				flip_stars();
			}
		}
	}

	if (kbd_F3_pressed)
	{
		find_input = 0;

		if (!docked)
		{
			if (current_screen != SCR_LEFT_VIEW)
			{
				current_screen = SCR_LEFT_VIEW;
				flip_stars();
			}
		}
	}

	if (kbd_F4_pressed)
	{
		find_input = 0;

		if (docked)
			equip_ship();
		else
		{
			if (current_screen != SCR_RIGHT_VIEW)
			{
				current_screen = SCR_RIGHT_VIEW;
				flip_stars();
			}
		}
	}


	if (kbd_F5_pressed)
	{
		find_input = 0;
		old_cross_x = -1;
		display_galactic_chart();
	}

	if (kbd_F6_pressed)
	{
		find_input = 0;
		old_cross_x = -1;
		display_short_range_chart();
	}

	if (kbd_F7_pressed)
	{
		find_input = 0;
		display_data_on_planet();
	}

	if (kbd_F8_pressed && (!witchspace))
	{
		find_input = 0;
		display_market_prices();
	}

	if (kbd_F9_pressed)
	{
		find_input = 0;
		display_commander_status();
	}

	if (kbd_F10_pressed)
	{
		find_input = 0;
		display_inventory();
	}

	if (kbd_F11_pressed)
	{
		find_input = 0;
		display_options();
	}

	if (find_input)
	{
		keyasc = kbd_read_key();

		if (kbd_enter_pressed)
		{
			find_input = 0;
			find_planet_by_name (find_name);
			return;
		}

		if (kbd_backspace_pressed)
		{
			delete_find_char();
			return;
		}

		if (isalpha(keyasc))
			add_find_char (keyasc);

		return;
	}

	if (kbd_y_pressed)
		y_pressed();

	if (kbd_n_pressed)
		n_pressed();


	if (kbd_fire_pressed)
	{
		if ((!docked) && (draw_lasers == 0))
			draw_lasers = fire_laser();
	}

	if (kbd_dock_pressed)
	{
		if (!docked && cmdr.docking_computer)
		{
			if (instant_dock)
				engage_docking_computer();
			else
				engage_auto_pilot();
		}
	}

	if (kbd_d_pressed)
		d_pressed();

	if (kbd_ecm_pressed)
	{
		if (!docked && cmdr.ecm)
			activate_ecm(1);
	}

	if (kbd_find_pressed)
		f_pressed ();

	if (kbd_hyperspace_pressed && (!docked))
	{
		if (kbd_ctrl_pressed)
			start_galactic_hyperspace();
		else
			start_hyperspace();
	}

	if (kbd_jump_pressed && (!docked) && (!witchspace))
	{
		jump_warp();
	}

	if (kbd_fire_missile_pressed)
	{
		if (!docked)
			fire_missile();
	}

	if (kbd_origin_pressed)
		o_pressed();

	if (kbd_pause_pressed)
		game_paused = 1;

	if (kbd_target_missile_pressed)
	{
		if (!docked)
			arm_missile();
	}

	if (kbd_unarm_missile_pressed)
	{
		if (!docked)
			unarm_missile();
	}

	if (kbd_inc_speed_pressed)
	{
		if (!docked)
		{
			if (flight_speed < myship.max_speed)
				flight_speed++;
		}
	}

	if (kbd_dec_speed_pressed)
	{
		if (!docked)
		{
			if (flight_speed > 1)
				flight_speed--;
		}
	}

	if (kbd_up_pressed)
		arrow_up();

	if (kbd_down_pressed)
		arrow_down();

	if (kbd_left_pressed)
		arrow_left();

	if (kbd_right_pressed)
		arrow_right();

	if (kbd_enter_pressed)
		return_pressed();

	if (kbd_energy_bomb_pressed)
	{
		if ((!docked) && (cmdr.energy_bomb))
		{
			detonate_bomb = 1;
			cmdr.energy_bomb = 0;
		}
	}

	if (kbd_escape_pressed)
	{
		if ((!docked) && (cmdr.escape_pod) && (!witchspace))
			run_escape_sequence();
	}
}


void set_commander_name (char *path)
{
	char *fname, *cname;
	char *slash;
	int i;

	slash = strrchr (path, '/');
	fname = slash ? slash + 1 : path;
	cname = cmdr.name;

	for (i = 0; i < 31; i++)
	{
		if (!isalnum(*fname))
			break;

		*cname++ = toupper(*fname++);
	}

	*cname = '\0';
}


void save_commander_screen (void)
{
	char path[255];
	int okay;
	int rv;

	current_screen = SCR_SAVE_CMDR;

	gfx_clear_display();
	gfx_display_centre_text (10, "SAVE COMMANDER", 140, GFX_COL_GOLD);
	gfx_draw_line (0, 36, 511, 36);
	gfx_update_screen();

	strcpy (path, cmdr.name);
	strcat (path, ".nkc");

	okay = gfx_request_file ("Save Commander", path, "nkc");

	if (!okay)
	{
		display_options();
		return;
	}

	rv = save_commander_file (path);

	if (rv)
	{
		gfx_display_centre_text (175, "Error Saving Commander!", 140, GFX_COL_GOLD);
		return;
	}

	gfx_display_centre_text (175, "Commander Saved.", 140, GFX_COL_GOLD);

	set_commander_name (path);
	saved_cmdr = cmdr;
	saved_cmdr.ship_x = docked_planet.d;
	saved_cmdr.ship_y = docked_planet.b;
}


void load_commander_screen (void)
{
	char path[255];
	int rv;

	gfx_clear_display();
	gfx_display_centre_text (10, "LOAD COMMANDER", 140, GFX_COL_GOLD);
	gfx_draw_line (0, 36, 511, 36);
	gfx_update_screen();


	strcpy (path, "jameson.nkc");

	rv = gfx_request_file ("Load Commander", path, "nkc");

	if (rv == 0)
		return;

	rv = load_commander_file (path);

	if (rv)
	{
		saved_cmdr = cmdr;
		gfx_display_centre_text (175, "Error Loading Commander!", 140, GFX_COL_GOLD);
		gfx_display_centre_text (200, "Press any key to continue.", 140, GFX_COL_GOLD);
		gfx_update_screen();
		{
			struct nkw_key k;
			nkw_clear_keys ();
			for (;;)
			{
				nkw_pump ();
				if (nkw_next_key (&k) && k.down)
					break;
				nks_pump ();
		nkw_sleep_ms (30);
			}
		}
		return;
	}

	restore_saved_commander();
	set_commander_name (path);
	saved_cmdr = cmdr;
	update_console();
}



void run_first_intro_screen (void)
{
	current_screen = SCR_INTRO_ONE;

	snd_play_midi (SND_ELITE_THEME, 1);

	initialise_intro1();

	for (;;)
	{
		update_intro1();

		snd_update_sound();          /* feeds the music: this loop does not go through the flight loop */
		gfx_update_screen();

		kbd_poll_keyboard();

		if (nk_quit_requested)
		{
			finish = 1;
			game_over = 1;
			snd_stop_midi();
			return;
		}

		if (nk_help_requested)
			show_help ();

		if (kbd_y_pressed)
		{
			snd_stop_midi();
			load_commander_screen();
			break;
		}

		if (kbd_n_pressed)
		{
			snd_stop_midi();
			break;
		}
	}

}



void run_second_intro_screen (void)
{
	current_screen = SCR_INTRO_TWO;

	snd_play_midi (SND_BLUE_DANUBE, 1);

	initialise_intro2();

	flight_speed = 3;
	flight_roll = 0;
	flight_climb = 0;

	for (;;)
	{
		update_intro2();

		snd_update_sound();
		gfx_update_screen();

		kbd_poll_keyboard();

		if (nk_quit_requested)
		{
			finish = 1;
			game_over = 1;
			break;
		}

		if (nk_help_requested)
			show_help ();

		if (kbd_space_pressed)
			break;
	}

	snd_stop_midi();
}



/*
 * Draw the game over sequence.
 */

void run_game_over_screen()
{
	int i;
	int newship;
	Matrix rotmat;
	int type;

	current_screen = SCR_GAME_OVER;
	gfx_set_clip_region (1, 1, 510, 383);

	flight_speed = 6;
	flight_roll = 0;
	flight_climb = 0;
	clear_universe();

	set_init_matrix (rotmat);

	newship = add_new_ship (SHIP_COBRA3, 0, 0, -400, rotmat, 0, 0);
	universe[newship].flags |= FLG_DEAD;

	for (i = 0; i < 5; i++)
	{
		type = (rand255() & 1) ? SHIP_CARGO : SHIP_ALLOY;
		newship = add_new_ship (type, (rand255() & 63) - 32,
								(rand255() & 63) - 32, -400, rotmat, 0, 0);
		universe[newship].rotz = ((rand255() * 2) & 255) - 128;
		universe[newship].rotx = ((rand255() * 2) & 255) - 128;
		universe[newship].velocity = rand255() & 15;
	}


	for (i = 0; i < 100; i++)
	{
		gfx_clear_display();
		update_starfield();
		update_universe();
		gfx_display_centre_text (190, "GAME OVER", 140, GFX_COL_GOLD);
		gfx_update_screen();
	}
}




/*
 * Draw a break pattern (for launching, docking and hyperspacing).
 * Just draw a very simple one for the moment.
 */

void display_break_pattern (void)
{
	int i;

	gfx_set_clip_region (1, 1, 510, 383);
	gfx_clear_display();

	for (i = 0; i < 20; i++)
	{
		gfx_draw_circle (256, 192, 30 + i * 15, GFX_COL_WHITE);
		gfx_update_screen();
	}


	if (docked)
	{
		check_mission_brief();
		display_commander_status();
		update_console();
	}
	else
		current_screen = SCR_FRONT_VIEW;
}


void info_message (char *message)
{
	strcpy (message_string, message);
	message_count = 37;
}


int main (void)
{
	nkw_exe_dir (exe_dir, sizeof (exe_dir));

	have_joystick = 0;
	read_config_file();
	if (speed_cap < 1)
		speed_cap = 1;

	if (gfx_graphics_startup() == 1)
	{
		return 1;
	}

	/* Start the sound system... */
	snd_sound_startup();

	/* Do any setup necessary for the keyboard... */
	kbd_keyboard_startup();

	finish = 0;
	auto_pilot = 0;


	while (!finish)
	{
		game_over = 0;
		initialise_game();
		dock_player();

		update_console();

		current_screen = SCR_FRONT_VIEW;
		run_first_intro_screen();
		if (!nk_quit_requested)
			run_second_intro_screen();
		if (nk_quit_requested)
			break;

		old_cross_x = -1;
		old_cross_y = -1;

		dock_player ();
		display_commander_status ();

		while (!game_over)
		{
			snd_update_sound();
			gfx_update_screen();
			gfx_set_clip_region (1, 1, 510, 383);

			rolling = 0;
			climbing = 0;

			handle_flight_keys ();

			if (nk_quit_requested)
				finish_game ();

			if (game_paused)
				continue;

			if (message_count > 0)
				message_count--;

			if (!rolling)
			{
				if (flight_roll > 0)
					decrease_flight_roll();

				if (flight_roll < 0)
					increase_flight_roll();
			}

			if (!climbing)
			{
				if (flight_climb > 0)
					decrease_flight_climb();

				if (flight_climb < 0)
					increase_flight_climb();
			}


			if (!docked)
			{
				gfx_acquire_screen();

				if ((current_screen == SCR_FRONT_VIEW) || (current_screen == SCR_REAR_VIEW) ||
					(current_screen == SCR_LEFT_VIEW) || (current_screen == SCR_RIGHT_VIEW) ||
					(current_screen == SCR_INTRO_ONE) || (current_screen == SCR_INTRO_TWO) ||
					(current_screen == SCR_GAME_OVER))
				{
					gfx_clear_display();
					update_starfield();
				}

				if (auto_pilot)
				{
					auto_dock();
					if ((mcount & 127) == 0)
						info_message ("Docking Computers On");
				}

				update_universe ();

				if (docked)
				{
					update_console();
					gfx_release_screen();
					continue;
				}

				if ((current_screen == SCR_FRONT_VIEW) || (current_screen == SCR_REAR_VIEW) ||
					(current_screen == SCR_LEFT_VIEW) || (current_screen == SCR_RIGHT_VIEW))
				{
					if (draw_lasers)
					{
						draw_laser_lines();
						draw_lasers--;
					}

					draw_laser_sights();
				}

				if (message_count > 0)
					gfx_display_centre_text (358, message_string, 120, GFX_COL_WHITE);

				if (hyper_ready)
				{
					display_hyper_status();
					if ((mcount & 3) == 0)
					{
						countdown_hyperspace();
					}
				}

				gfx_release_screen();

				mcount--;
				if (mcount < 0)
					mcount = 255;

				if ((mcount & 7) == 0)
					regenerate_shields();

				if ((mcount & 31) == 10)
				{
					if (energy < 50)
					{
						info_message ("ENERGY LOW");
						snd_play_sample (SND_BEEP);
					}

					update_altitude();
				}

				if ((mcount & 31) == 20)
					update_cabin_temp();

				if ((mcount == 0) && (!witchspace))
					random_encounter();

				cool_laser();
				time_ecm();

				update_console();
			}

			if (current_screen == SCR_BREAK_PATTERN)
				display_break_pattern();

			if (cross_timer > 0)
			{
				cross_timer--;
				if (cross_timer == 0)
				{
    				show_distance_to_planet();
				}
			}

			if ((cross_x != old_cross_x) ||
				(cross_y != old_cross_y))
			{
				if (old_cross_x != -1)
					draw_cross (old_cross_x, old_cross_y);

				old_cross_x = cross_x;
				old_cross_y = cross_y;

				draw_cross (old_cross_x, old_cross_y);
			}
		}

		if (!finish)
			run_game_over_screen();
	}

	snd_sound_shutdown();

	gfx_graphics_shutdown ();

	return 0;
}
