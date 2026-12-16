/* Sound for the EPOC32 port: software mixer feeding the ER5 sound driver (RDevSound, A-law 8 kHz).
 * Implemented in epoc/epocsnd.cpp; the game side (src/nk_sound.c) uses only this C interface. */
#ifndef NKSND_H
#define NKSND_H
#ifdef __cplusplus
extern "C" {
#endif
/* Open the sound driver. Returns 0 on success, nonzero if the machine has no usable sound device
 * (the game then runs silent). */
int  nks_open(void);
void nks_close(void);
/* Register an effect or tune: loaded into memory (effects) or streamed from file (music).
 * Returns a handle >= 0, or -1. */
int  nks_load_effect(const char *path);
int  nks_load_stream(const char *path);
/* Start playing. Effects are mixed (up to 6 at once); at most one stream plays (the music). */
void nks_play(int handle, int volume /* 0..255 */, int loop);
void nks_stop_stream(void);
void nks_set_volume(int effects, int music);   /* 0..255 each */
/* Called every game frame from the main loop: tops up the driver buffers. Cheap when nothing plays. */
void nks_pump(void);
#ifdef __cplusplus
}
#endif
#endif
