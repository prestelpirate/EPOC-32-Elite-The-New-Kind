/*
 * Elite - The New Kind, EPOC32 port: sound.
 *
 * Replaces the Allegro sound.c.  The 14 effects and the two tunes were converted to 8 kHz A-law
 * (tools/make_sound.py) because that is the one format the ER5 sound driver plays.  epoc/epocsnd.cpp
 * mixes them and feeds the driver in 100 ms blocks; snd_update_sound() runs once per frame and
 * only tops up the queue, so sound never blocks the frame loop.
 *
 * The "retrigger lock-out" of the Allegro version is kept: an effect that was just started is not
 * restarted until its runtime (in game frames) is over.
 */
#include <stdio.h>
#include <string.h>
#include "sound.h"
#include "elite.h"
#include "nkplat.h"
#include "nksnd.h"

#define NUM_SAMPLES 14

static int sound_ok;

struct sound_sample
{
	const char *name;
	int runtime;
	int timeleft;
	int handle;
};

static struct sound_sample sample_list[NUM_SAMPLES] =
{
	{"launch",    32, 0, -1},
	{"crash",      7, 0, -1},
	{"dock",      36, 0, -1},
	{"gameover",  24, 0, -1},
	{"pulse",      4, 0, -1},
	{"hitem",      4, 0, -1},
	{"explode",   23, 0, -1},
	{"ecm",       23, 0, -1},
	{"missile",   25, 0, -1},
	{"hyper",     37, 0, -1},
	{"incom1",     4, 0, -1},
	{"incom2",     5, 0, -1},
	{"beep",       2, 0, -1},
	{"boop",       7, 0, -1},
};

static int tune_handle[2] = { -1, -1 };
static int music_playing = -1;      /* tune currently playing, or -1 */
static int music_repeat;

void snd_sound_startup (void)
{
	char file[300], rel[64];
	int i;

	sound_ok = 0;
	if (nks_open () != 0)
		return;
	sound_ok = 1;

	for (i = 0; i < NUM_SAMPLES; i++)
	{
		snprintf (rel, sizeof (rel), "sound/%s.al", sample_list[i].name);
		nkp_data_path (file, sizeof (file), rel);
		sample_list[i].handle = nks_load_effect (file);
	}
	nkp_data_path (file, sizeof (file), "sound/theme.al");
	tune_handle[0] = nks_load_stream (file);
	nkp_data_path (file, sizeof (file), "sound/danube.al");
	tune_handle[1] = nks_load_stream (file);
}

void snd_sound_shutdown (void)
{
	if (!sound_ok)
		return;
	nks_close ();
	sound_ok = 0;
}

void snd_play_sample (int sample_no)
{
	if (!sound_ok || !sound_on_setting)
		return;
	if (sample_no < 0 || sample_no >= NUM_SAMPLES)
		return;
	if (sample_list[sample_no].timeleft != 0)
		return;

	sample_list[sample_no].timeleft = sample_list[sample_no].runtime;
	nks_play (sample_list[sample_no].handle, 255, 0);
}

void snd_update_sound (void)
{
	int i;

	if (!sound_ok)
		return;
	for (i = 0; i < NUM_SAMPLES; i++)
		if (sample_list[i].timeleft > 0)
			sample_list[i].timeleft--;

	nks_pump ();
}

void snd_play_midi (int midi_no, int repeat)
{
	if (!sound_ok)
		return;
	if (midi_no < 0 || midi_no > 1)
		return;
	music_playing = midi_no;
	music_repeat = repeat;
	if (!music_on_setting)
		return;
	nks_play (tune_handle[midi_no], 255, repeat);
}

void snd_stop_midi (void)
{
	if (!sound_ok)
		return;
	music_playing = -1;
	nks_stop_stream ();
}

/* Sound / Music settings changed in the game settings screen */
void snd_apply_settings (void)
{
	if (!sound_ok)
		return;
	if (!music_on_setting)
		nks_stop_stream ();
	else if (music_playing >= 0)
		nks_play (tune_handle[music_playing], 255, music_repeat);
}
