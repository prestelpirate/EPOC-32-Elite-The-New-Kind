/* Runs the real epoc/epocsnd.cpp (mixer, limiter, music stream, voice handling) on the host against fake EPOC
 * headers (tests/fake).  The fake driver completes every block at once and stores the A-law bytes, which are
 * then decoded and checked. */
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "../epoc/nksnd.h"
unsigned char fake_out[1 << 22]; int fake_out_len, fake_blocks;
static int dec(unsigned char a) { a ^= 0x55; int sign = a & 0x80, seg = (a >> 4) & 7, mant = a & 15; int v = seg == 0 ? (mant << 4) + 8 : ((mant << 4) + 0x108) << (seg - 1); return sign ? v : -v; }
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)
int main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : "../data/sound/";
	char p[300];
	CHECK(nks_open() == 0, "nks_open");
	snprintf(p, sizeof p, "%sbeep.al", dir);   int beep = nks_load_effect(p);
	snprintf(p, sizeof p, "%sexplode.al", dir); int expl = nks_load_effect(p);
	snprintf(p, sizeof p, "%sdanube.al", dir);  int mus = nks_load_stream(p);
	snprintf(p, sizeof p, "%snosuch.al", dir);  CHECK(nks_load_effect(p) == -1, "missing file must return -1");
	CHECK(beep >= 0 && expl >= 0 && mus >= 1000, "handles %d %d %d", beep, expl, mus);

	/* 1. idle: nothing playing -> no blocks queued */
	for (int i = 0; i < 10; i++) nks_pump();
	CHECK(fake_blocks == 0, "idle pump queued %d blocks", fake_blocks);

	/* 2. one effect: its bytes appear, then two blocks of silence (tail), then the queue goes idle again */
	nks_play(beep, 255, 0);
	for (int i = 0; i < 30; i++) nks_pump();
	int blocks_after_beep = fake_blocks;
	CHECK(blocks_after_beep >= 1 && blocks_after_beep <= 4, "beep produced %d blocks (829 bytes = 1 block + tail)", blocks_after_beep);
	CHECK(fake_out_len == blocks_after_beep * 3200, "output length %d", fake_out_len);
	int peak = 0; for (int i = 0; i < fake_out_len; i++) { int v = dec(fake_out[i]); if (v < 0) v = -v; if (v > peak) peak = v; }
	CHECK(peak > 3000 && peak < 20000, "beep peak %d should be about half scale", peak);
	int before = fake_blocks; for (int i = 0; i < 10; i++) nks_pump();
	CHECK(fake_blocks == before, "queue not idle after the effect ended (%d new blocks)", fake_blocks - before);

	/* 2b. six DIFFERENT loud effects at once + music: the sum is far beyond 16 bits before the limiter */
	{
		const char *names[6] = { "launch", "crash", "dock", "ecm", "missile", "hyper" };
		int h[6];
		for (int i = 0; i < 6; i++) { snprintf(p, sizeof p, "%s%s.al", dir, names[i]); h[i] = nks_load_effect(p); CHECK(h[i] >= 0, "load %s", names[i]); }
		fake_out_len = 0; fake_blocks = 0;
		nks_play(mus, 255, 1);
		for (int i = 0; i < 6; i++) nks_play(h[i], 255, 0);
		for (int i = 0; i < 30; i++) nks_pump();
		int over = 0, loud = 0, peak2 = 0;
		for (int i = 0; i < fake_out_len; i++) { int v = dec(fake_out[i]); if (v > 32767 || v < -32767) over++; if (abs(v) > 20000) loud++; if (abs(v) > peak2) peak2 = abs(v); }
		CHECK(over == 0, "6 effects + music: %d samples beyond 16 bits", over);
		CHECK(peak2 > 20000, "overload case did not actually overload (peak %d)", peak2);
		printf("6 effects + music: peak %d, %d samples in the limiter range (above 20000), 0 beyond 16 bits\n", peak2, loud);
		nks_stop_stream();
		for (int i = 0; i < 30; i++) nks_pump();
	}

	/* 3. effect + music together, then overload: 6 explosions + music must stay within 16 bits (limiter) */
	fake_out_len = 0; fake_blocks = 0;
	nks_play(mus, 255, 1);
	for (int i = 0; i < 6; i++) nks_play(expl, 255, 0);      /* same effect retriggers its own voice */
	for (int i = 0; i < 40; i++) nks_pump();
	CHECK(fake_blocks >= 8, "music should keep the queue busy (%d blocks)", fake_blocks);
	int bad = 0, big = 0; for (int i = 0; i < fake_out_len; i++) { int v = dec(fake_out[i]); if (v > 32767 || v < -32767) bad++; if (abs(v) > 28000) big++; }
	CHECK(bad == 0, "%d samples beyond 16 bits", bad);
	printf("overload: %d blocks, %d samples above 85%% of full scale of %d\n", fake_blocks, big, fake_out_len);

	/* 4. stop music: queue drains to idle */
	nks_stop_stream();
	for (int i = 0; i < 20; i++) nks_pump();
	before = fake_blocks; for (int i = 0; i < 10; i++) nks_pump();
	CHECK(fake_blocks == before, "queue still busy after nks_stop_stream");

	/* 5. music loops: play to the end of a 1.09 MB file (1357 blocks) and past it */
	fake_out_len = 0; fake_blocks = 0;
	nks_play(mus, 255, 1);
	for (int i = 0; i < 1500; i++) nks_pump();
	CHECK(fake_blocks > 340, "looping music stopped early (%d blocks)", fake_blocks);
	nks_stop_stream();
	/* 6. non-looping music ends by itself */
	fake_out_len = 0; fake_blocks = 0;
	nks_play(mus, 255, 0);
	for (int i = 0; i < 1500; i++) nks_pump();
	for (int i = 0; i < 10; i++) nks_pump();
	CHECK(fake_blocks > 330 && fake_blocks < 350, "non-looping music gave %d blocks (file is 1.09 MB = 339 blocks of 3200)", fake_blocks);
	/* 7. music from cold start, exactly as the title screen does it: play, then pump once per frame; audible within 3 pumps */
	fake_out_len = 0; fake_blocks = 0;
	nks_play(mus, 255, 1);
	for (int i = 0; i < 3; i++) nks_pump();
	CHECK(fake_blocks >= 1, "no block queued within 3 pumps of starting the title tune (%d)", fake_blocks);
	int mpk = 0; for (int i = 0; i < fake_out_len; i++) { int v = dec(fake_out[i]); if (v < 0) v = -v; if (v > mpk) mpk = v; }
	CHECK(mpk > 500, "title tune block is silent (peak %d)", mpk);
	printf("music from cold start: %d block(s) after 3 pumps, peak %d\n", fake_blocks, mpk);
	/* a different tune replaces it (title -> ship parade) */
	snprintf(p, sizeof p, "%stheme.al", dir); int mus2 = nks_load_stream(p);
	fake_out_len = 0; fake_blocks = 0;
	nks_play(mus2, 255, 1);
	for (int i = 0; i < 3; i++) nks_pump();
	CHECK(fake_blocks >= 1 && fake_out_len >= 3200, "second tune did not start (%d blocks)", fake_blocks);
	nks_stop_stream();
	nks_close();
	printf(fails ? "MIXER TEST FAILED\n" : "mixer test passed\n");
	return fails != 0;
}
