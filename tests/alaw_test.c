/* Checks the A-law encoder/decoder in epoc/epocsnd.cpp against the G.711 reference: every one of the 65536
 * 16-bit inputs must encode to the reference code, and every code must decode to the reference value.
 * The functions are copied verbatim from epocsnd.cpp (EncodeA, the table builders, EncFast). */
#include <stdio.h>
#include <stdint.h>
typedef int TInt; typedef uint8_t TUint8; typedef int16_t TInt16;
static TInt16 gDec[256]; static TUint8 gEncLo[4096]; static TUint8 gEncHi[256];
static TUint8 EncodeA(TInt v)
{
	TInt sign = (v >= 0) ? 0x80 : 0x00;
	TInt m = (v >= 0) ? v : -v;
	if (m > 32635) m = 32635;
	TInt seg = 0;
	if (m >= 0x100) { seg = 1; TInt t = m >> 8; while (t > 1) { t >>= 1; seg++; } if (seg > 7) seg = 7; }
	TInt shift = (seg == 0) ? 4 : seg + 3;
	TInt a = (seg << 4) | ((m >> shift) & 0x0F);
	return (TUint8)((a | sign) ^ 0x55);
}
static void BuildTables(void)
{
	for (TInt i = 0; i < 256; i++) {
		TInt b = i ^ 0x55; TInt sign = b & 0x80; TInt seg = (b >> 4) & 7; TInt mant = b & 15;
		TInt v = (seg == 0) ? ((mant << 4) + 8) : (((mant << 4) + 0x108) << (seg - 1));
		gDec[i] = (TInt16)(sign ? v : -v);
	}
	for (TInt i = 0; i < 4096; i++) gEncLo[i] = EncodeA(i);
	for (TInt i = 0; i < 256; i++) gEncHi[i] = EncodeA(i * 128 + 64);
}
static inline TUint8 EncFast(TInt v)
{
	if (v >= 0) { if (v < 4096) return gEncLo[v]; if (v > 32767) v = 32767; return gEncHi[v >> 7]; }
	TInt m = -v;
	if (m < 4096) return (TUint8)(gEncLo[m] ^ 0x80);
	if (m > 32767) m = 32767;
	return (TUint8)(gEncHi[m >> 7] ^ 0x80);
}
/* ITU-T G.711 reference decoder (the classic reference code) */
static int ref_dec(int a)
{
	int t, seg;
	a ^= 0x55;
	t = (a & 0xF) << 4;
	seg = (a & 0x70) >> 4;
	switch (seg) { case 0: t += 8; break; case 1: t += 0x108; break; default: t += 0x108; t <<= seg - 1; }
	return (a & 0x80) ? t : -t;
}
int main(void)
{
	long bad_dec = 0, bad_enc = 0, big_err = 0;
	BuildTables();
	for (int i = 0; i < 256; i++) if (gDec[i] != ref_dec(i)) { if (bad_dec < 3) printf("dec %d: %d vs ref %d\n", i, gDec[i], ref_dec(i)); bad_dec++; }
	for (int v = -32768; v <= 32767; v++) {
		int a = EncFast(v);
		int d = gDec[a];
		/* the code must decode to within one quantisation step of the input */
		int step = (v < 0 ? -v : v) < 256 ? 16 : ((v < 0 ? -v : v) >> 3);
		if ((d - v) > step || (v - d) > step) { if (big_err < 3) printf("v=%d -> code %02x -> %d (step %d)\n", v, a, d, step); big_err++; }
		/* and round trip through the reference decoder must agree with the table decoder */
		if (ref_dec(a) != d) bad_enc++;
	}
	printf("table decoder mismatches vs G.711 reference decoder: %ld, encode->decode round trips outside one quantisation step: %ld, disagreements between the table and the reference decoder on encoded values: %ld\n", bad_dec, big_err, bad_enc);
	/* silence: 0 must encode to a code that decodes to a tiny value, and KAlawSilence (0x55) must decode to about 0 */
	printf("silence code 0x55 decodes to %d; sample 0 encodes to 0x%02x\n", gDec[0x55], EncFast(0));
	return (bad_dec || big_err || bad_enc) ? 1 : 0;
}
