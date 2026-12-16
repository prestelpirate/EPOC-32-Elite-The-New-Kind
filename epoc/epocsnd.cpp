// EPOC32 (ER5) sound for Elite - The New Kind.
//
// The ER5 sound driver (RDevSound, esound.ldd, in the Series 7 ROM) plays 8 kHz A-law data:
// PlayAlawData(status, descriptor) queues a block and completes when it has been played.  There
// is no mixing in the driver, so this file is a small software mixer:
//   * every effect is a block of A-law bytes held in memory (the 14 effects total about 135 KB);
//   * the music is streamed from its file in small reads (the files are 0.7 MB and 1.1 MB);
//   * each 100 ms (3200 byte in basndda.h) chunk is built by decoding the
//     active voices to 16-bit, summing with clipping and re-encoding to A-law;
//   * two chunks are always queued, so the driver never runs dry, and nks_pump() only checks the
//     request status (never waits), so the game's frame loop is not blocked.
// Cost: one chunk is 800 samples per voice, built once per 100 ms: a few thousand instructions.
#include <e32base.h>
#include <e32std.h>
#include <f32file.h>
#include <d32snd.h>
#include "nksnd.h"

#define CHUNK        3200         // bytes per request = 400 ms at 8 kHz (one request outstanding, so it must outlast a slow frame)
#define NBUF         3            // blocks in flight / being built
#define MAX_EFFECTS  24
#define MAX_VOICES   6

static RDevSound *gDevP = 0;      // heap objects, like the window code: no reliance on static constructors
#define gDev (*gDevP)
static TBool gOpen = EFalse;
static TBool gLoaded = EFalse;

struct Effect { TUint8 *data; TInt len; };
static Effect gEff[MAX_EFFECTS];
static TInt gNEff = 0;

struct Voice { const TUint8 *p; const TUint8 *end; TInt vol; TInt loop; const TUint8 *start; };
static Voice gVoice[MAX_VOICES];

// music stream
static RFs *gFsP = 0;
#define gFs (*gFsP)
static TBool gMusOpen = EFalse, gMusPlaying = EFalse, gMusLoop = EFalse;
static TInt gMusSize = 0, gMusPos = 0;
static TInt gMusCur = -1;            // index into gMusName of the tune that is playing
static TInt gMusLen = 0;
// plain char paths (no TFileName statics, whose constructors may not have run)
static TFileName *gMusName[4];     // heap copies of the converted names: play reuses exactly what the probe opened
static TInt gNMus = 0;
static TUint8 gMusBuf[CHUNK];
static TInt gMusAvail = 0, gMusAt = 0;
// Headroom: the effects are normalised to 90% of full scale, so two or three playing together would clip
// (measured: with 4 effects at full level 43% of samples exceed 16 bits).  Effects play at half level and
// the music a little under that; the sum goes through a soft limiter (see Limit) instead of a hard clip.
static TInt gVolEff = 128, gVolMus = 100;

static void ToTFileName(const char *path, TFileName &out)
{
	out.Zero();
	for (const char *p = path; *p && out.Length() < out.MaxLength(); p++)
		out.Append((TChar)((*p == '/') ? '\\' : *p));
}

// A-law tables
static TInt16 gDec[256];
static TUint8 gEncLo[4096];       // magnitudes 0..4095 (step 1) -> code (positive, before sign/xor)
static TUint8 gEncHi[256];        // magnitudes 4096..32767 (step 128) -> code

static TUint8 EncodeA(TInt v)     // v: 16 bit signed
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

static void BuildTables()
{
	for (TInt i = 0; i < 256; i++) {
		TInt b = i ^ 0x55;
		TInt sign = b & 0x80;
		TInt seg = (b >> 4) & 7;
		TInt mant = b & 15;
		TInt v = (seg == 0) ? ((mant << 4) + 8) : (((mant << 4) + 0x108) << (seg - 1));
		gDec[i] = (TInt16)(sign ? v : -v);
	}
	for (TInt i = 0; i < 4096; i++) gEncLo[i] = EncodeA(i);
	for (TInt i = 0; i < 256; i++) gEncHi[i] = EncodeA(i * 128 + 64);
}

// Soft limiter: linear up to 20000, then the excess is compressed 4:1 and the result capped at 32767.
// Where several loud effects overlap this rounds the peaks instead of flat-topping them (harsh).
static inline TInt Limit(TInt v)
{
	if (v > 20000) { v = 20000 + ((v - 20000) >> 2); if (v > 32767) v = 32767; }
	else if (v < -20000) { v = -20000 - (((-v) - 20000) >> 2); if (v < -32767) v = -32767; }
	return v;
}

static inline TUint8 EncFast(TInt v)
{
	v = Limit(v);
	if (v >= 0) {
		if (v < 4096) return gEncLo[v];
		if (v > 32767) v = 32767;
		return gEncHi[v >> 7];
	}
	TInt m = -v;
	if (m < 4096) return (TUint8)(gEncLo[m] ^ 0x80);
	if (m > 32767) m = 32767;
	return (TUint8)(gEncHi[m >> 7] ^ 0x80);
}

// Two blocks queued at all times; each has its own request status.
static TUint8 gBlk[NBUF][CHUNK];
static TRequestStatus gSt[NBUF];
// The driver reads the descriptor ASYNCHRONOUSLY, after PlayAlawData has returned, so it must outlive the call:
// one persistent descriptor per block (a TPtrC8 on the stack would be gone by then: KERN-EXEC 3).
// Built in nks_open, not by a static initialiser (EPOC exes do not reliably run C++ static constructors).
static TPtrC8 *gDesc[NBUF];
static TBool gBusy[NBUF];
static TInt gNextBlk = 0;
static TBool gSilentQueued = EFalse;
static TInt gIdleChunks = 0;

static TBool AnyVoice()
{
	for (TInt i = 0; i < MAX_VOICES; i++) if (gVoice[i].p) return ETrue;
	return gMusPlaying;
}

static void RefillMusic()
{
	gMusAt = 0; gMusAvail = 0;
	if (!gMusPlaying) return;
	if (gMusPos >= gMusLen) {
		if (gMusLoop) gMusPos = 0;
		else { gMusPlaying = EFalse; return; }
	}
	TInt n = gMusLen - gMusPos;
	if (n > CHUNK) n = CHUNK;
	{
		RFile f;
		TInt err = f.Open(gFs, *gMusName[gMusCur], EFileRead);
		TPtr8 d(gMusBuf, 0, CHUNK);
		if (err == KErrNone) { err = f.Read(gMusPos, d, n); f.Close(); }
		if (err != KErrNone || d.Length() <= 0) { gMusPlaying = EFalse; return; }
		n = d.Length();
	}
	gMusPos += n;
	gMusAvail = n;
}

// Build one chunk: sum of active voices and the music, back to A-law.
static void BuildChunk(TUint8 *out)
{
	static TInt acc[CHUNK];                 // static: keeps 3 KB off the stack
	TBool any = EFalse;
	for (TInt i = 0; i < CHUNK; i++) acc[i] = 0;

	for (TInt v = 0; v < MAX_VOICES; v++) {
		Voice &vo = gVoice[v];
		if (!vo.p) continue;
		any = ETrue;
		TInt n = (TInt)(vo.end - vo.p);
		TInt cnt = (n < CHUNK) ? n : CHUNK;
		const TUint8 *p = vo.p;
		TInt vol = vo.vol;
		for (TInt i = 0; i < cnt; i++) acc[i] += (gDec[p[i]] * vol) >> 8;
		vo.p += cnt;
		if (vo.p >= vo.end) vo.p = 0;
	}
	if (gMusPlaying) {
		any = ETrue;
		TInt i = 0;
		TInt vol = gVolMus;
		while (i < CHUNK && gMusPlaying) {
			if (gMusAt >= gMusAvail) RefillMusic();
			if (!gMusPlaying) break;
			TInt n = gMusAvail - gMusAt;
			if (n > CHUNK - i) n = CHUNK - i;
			for (TInt k = 0; k < n; k++) acc[i + k] += (gDec[gMusBuf[gMusAt + k]] * vol) >> 8;
			gMusAt += n; i += n;
		}
	}
	if (!any) {
		for (TInt i = 0; i < CHUNK; i++) out[i] = (TUint8)KAlawSilence;
		return;
	}
	for (TInt i = 0; i < CHUNK; i++) out[i] = EncFast(acc[i]);
}

extern "C" int nks_open(void)
{
	BuildTables();
	for (TInt i = 0; i < MAX_VOICES; i++) gVoice[i].p = 0;
	// The Eikon server loads ESOUND.LDD at boot; loading it again is harmless (KErrAlreadyExists) and
	// covers a machine where it is not resident yet.
	User::LoadLogicalDevice(_L("ESOUND.LDD"));
	gDevP = new RDevSound;
	gFsP = new RFs;
	if (!gDevP || !gFsP) return 1;
	TInt err = gDev.Open();
	if (err != KErrNone) return 1;
	TSoundConfig cfg;
	gDev.Config(cfg);
	cfg().iVolume = EVolumeMedium;
	cfg().iAlawBufferSize = 8000;                 // 1 s driver buffer, as the system's own players use
	err = gDev.SetConfig(cfg);
	if (err != KErrNone) { gDev.Close(); return 1; }
	err = gDev.PreparePlayAlawBuffer();
	if (err != KErrNone) { gDev.Close(); return 1; }
	if (gFs.Connect() != KErrNone) { gDev.Close(); return 1; }
	for (TInt i = 0; i < NBUF; i++) {
		gBusy[i] = EFalse;
		gSt[i] = KRequestPending;
		gDesc[i] = new TPtrC8(gBlk[i], CHUNK);
		if (!gDesc[i]) { gDev.Close(); return 1; }
	}
	gOpen = ETrue;
	return 0;
}

extern "C" void nks_close(void)
{
	if (!gOpen) return;
	for (TInt i = 0; i < NBUF; i++)
		if (gBusy[i]) { gDev.PlayCancel(); User::WaitForRequest(gSt[i]); gBusy[i] = EFalse; }
	gDev.FlushPlayBuffer();
	gDev.Close();
	for (TInt i = 0; i < NBUF; i++) { delete gDesc[i]; gDesc[i] = 0; }
	delete gDevP; gDevP = 0;
	nks_stop_stream();
	for (TInt i = 0; i < 4; i++) { delete gMusName[i]; gMusName[i] = 0; }
	gFs.Close();
	delete gFsP; gFsP = 0;
	for (TInt i = 0; i < gNEff; i++) { User::Free(gEff[i].data); gEff[i].data = 0; }
	gNEff = 0;
	gOpen = EFalse;
}


extern "C" int nks_load_effect(const char *path)
{
	if (!gOpen || gNEff >= MAX_EFFECTS) return -1;
	TFileName fn; ToTFileName(path, fn);
	RFile f;
	if (f.Open(gFs, fn, EFileRead) != KErrNone) return -1;
	TInt size = 0;
	if (f.Size(size) != KErrNone || size <= 0) { f.Close(); return -1; }
	TUint8 *buf = (TUint8 *)User::Alloc(size);
	if (!buf) { f.Close(); return -1; }
	TPtr8 d(buf, 0, size);
	TInt err = f.Read(d, size);
	f.Close();
	if (err != KErrNone || d.Length() != size) { User::Free(buf); return -1; }
	gEff[gNEff].data = buf; gEff[gNEff].len = size;
	return gNEff++;
}

// Music "handles" are 1000 + index so they cannot be confused with effect handles.
extern "C" int nks_load_stream(const char *path)
{
	if (!gOpen || gNMus >= 4) return -1;
	gMusName[gNMus] = new TFileName;
	if (!gMusName[gNMus]) return -1;
	ToTFileName(path, *gMusName[gNMus]);
	TFileName &fn = *gMusName[gNMus];
	RFile f;
	TInt lerr = f.Open(gFs, fn, EFileRead | EFileShareAny);
	if (lerr != KErrNone) { delete gMusName[gNMus]; gMusName[gNMus] = 0; return -1; }
	f.Close();
	return 1000 + gNMus++;
}

extern "C" void nks_stop_stream(void)
{
	gMusPlaying = EFalse;
	gMusCur = -1;
	gMusLen = 0;
}

extern "C" void nks_play(int handle, int volume, int loop)
{
	if (!gOpen || handle < 0) return;
	if (handle >= 1000) {
		// Music is streamed from its file with positioned reads in CHUNK pieces: no big allocation (the tunes are
		// 0.7 and 1.1 MB; the Series 7 has 16 MB in total).  The file stays open while the tune plays.
		nks_stop_stream();
		TInt mi = handle - 1000;
		if (mi < 0 || mi >= gNMus || !gMusName[mi]) return;
		TFileName &fn = *gMusName[mi];
		// Open on a plain stack RFile, exactly like the effects loader (which works on the netBook), then read the
		// tune with positioned reads from a heap copy of the handle.  1.4 opened a heap-allocated RFile and got
		// KErrBadName (-28) for the same name the probe had just opened without trouble.
		RFile f;
		TInt oerr = f.Open(gFs, fn, EFileRead);
		if (oerr != KErrNone) return;
		TInt size = 0;
		TInt serr = f.Size(size);
		if (serr != KErrNone || size <= 0) { f.Close(); return; }
		// the stack RFile is closed after each chunk read instead of being kept: reopen per chunk is cheap on a
		// local card, and it removes any question about handle ownership across calls
		f.Close();
		gMusLen = size;
		gMusLoop = loop ? ETrue : EFalse;
		gMusPlaying = ETrue; gMusAt = 0; gMusAvail = 0; gMusPos = 0;
		gMusCur = mi;
		return;
	}
	if (handle >= gNEff || !gEff[handle].data) return;
	// retrigger the same effect on its own voice, else take a free voice, else steal the oldest
	TInt slot = -1;
	for (TInt i = 0; i < MAX_VOICES; i++) if (gVoice[i].p && gVoice[i].start == gEff[handle].data) { slot = i; break; }
	if (slot < 0) for (TInt i = 0; i < MAX_VOICES; i++) if (!gVoice[i].p) { slot = i; break; }
	if (slot < 0) slot = 0;
	gVoice[slot].start = gEff[handle].data;
	gVoice[slot].p = gEff[handle].data;
	gVoice[slot].end = gEff[handle].data + gEff[handle].len;
	gVoice[slot].vol = (volume * gVolEff) >> 8;      // volume 255 x gVolEff 128 -> 127 (about half scale)
	gVoice[slot].loop = loop;
}

extern "C" void nks_set_volume(int effects, int music)
{
	gVolEff = effects; gVolMus = music;
}

// Called once per game frame. Never waits: only completes finished blocks and queues new ones.
extern "C" void nks_pump(void)
{
	if (!gOpen) return;
	// collect finished blocks
	for (TInt i = 0; i < NBUF; i++) {
		if (gBusy[i] && gSt[i] != KRequestPending) {
			User::WaitForRequest(gSt[i]);       // already complete: returns at once, consumes the signal
			gBusy[i] = EFalse;
		}
	}
	// keep up to two blocks queued, but only while something is playing (an idle driver stays idle,
	// which saves power and CPU); a block of silence follows the last sound so it is not cut off
	TInt queued = 0;
	for (TInt i = 0; i < NBUF; i++) if (gBusy[i]) queued++;
	// ONE outstanding request at a time, the pattern Symbian's own CSoundSampler uses (one TBuf8<800> member,
	// refilled when the request completes).  Several outstanding PlayAlawData requests on one channel are not
	// documented as supported.  The driver's own 1 s buffer (iAlawBufferSize) covers the gap between a block
	// completing and the next frame refilling it.
	while (queued < 1) {
		if (!AnyVoice()) {
			if (gIdleChunks > 0) { gIdleChunks--; }
			else break;
		} else gIdleChunks = 2;
		TInt b = gNextBlk;
		if (gBusy[b]) break;
		BuildChunk(gBlk[b]);
		gSt[b] = KRequestPending;                 // the driver completes it; it must start out pending
		gDev.PlayAlawData(gSt[b], *gDesc[b]);
		gBusy[b] = ETrue;
		gNextBlk = (gNextBlk + 1) % NBUF;
		queued++;
	}
}
