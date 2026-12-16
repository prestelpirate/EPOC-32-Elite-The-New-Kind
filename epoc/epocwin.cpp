// EPOC32 (ER5) window-server front end for Elite - The New Kind.
//
// One full-screen window; the game draws into an 8-bit indexed frame in plain C
// (src/nk_gfx.c). nkw_present() converts that frame to the window with
// CFbsBitmap + CWindowGc::BitBlt, once per game tick.
//
// Keyboard: the window server delivers EEventKeyDown / EEventKeyUp with scan
// codes, which gives true "key held" state for the flight controls. EEventKey
// (the character event) is used for typed text (planet find, commander name).
#include <e32base.h>
#include <e32keys.h>
#include <f32file.h>
#include <w32std.h>
#include <gdi.h>
#include <fbs.h>
#include "nkwin.h"

static RWsSession gWs;
static RWindowGroup *gGroupP = 0;
static RWindow *gWinP = 0;
#define gGroup (*gGroupP)
#define gWin (*gWinP)
static CWsScreenDevice *gDev = 0;
static CWindowGc *gGc = 0;
static CFbsBitmap *gBmp = 0;            // 8-bit off-screen bitmap (EColor256), size of the game frame
static TSize gScreen;
static TBool gOpen = EFalse, gFbs = EFalse;
static TRequestStatus gEvStat, gRdStat;
static TBool gEvPending = EFalse, gRdPending = EFalse;
static CTrapCleanup *gCleanup = 0;
static TRgb gPal[256];
static TUint8 gMap[256];                 // game colour index -> EColor256 colour index
static TBool gHaveFrame = EFalse;
static TInt gFrameW = 0, gFrameH = 0, gDx = 0, gDy = 0;
static TInt gViewOff = 0;
static TInt gLastOff = -1, gLastDx = -1, gLastDy = -1;
static TBool gBordersDone = EFalse;

// key state
static TUint8 gHeld[NKS_MAX];
#define KQ 64
static struct nkw_key gQ[KQ];
static int gQh = 0, gQt = 0;
static unsigned gMods = 0;

static void Enqueue(int scan, int down, int ch)
{
	int n = (gQt + 1) % KQ;
	if (n == gQh) return;                // full: drop
	gQ[gQt].scan = scan; gQ[gQt].down = down; gQ[gQt].ch = ch; gQ[gQt].mods = gMods;
	gQt = n;
}

static void Arm()
{
	if (!gEvPending) { gWs.EventReady(&gEvStat); gEvPending = ETrue; }
	if (!gRdPending) { gWs.RedrawReady(&gRdStat); gRdPending = ETrue; }
}

// ---------------------------------------------------------------- drawing
// ---- painting -------------------------------------------------------------
// Flicker rule: the visible window is touched ONCE per frame, by ONE BitBlt of a finished
// off-screen bitmap that covers every pixel it replaces.  Nothing is cleared first (the old
// code filled the whole window black and then blitted over it, so every frame showed a black
// flash).  The strips of window outside the frame are painted only when the window server asks
// for a redraw (and once at start-up), never per frame.
static void FillBorders(const TRect &aClip)
{
	gGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
	gGc->SetBrushColor(KRgbBlack);
	gGc->SetPenStyle(CGraphicsContext::ENullPen);
	TRect frame(TPoint(gDx, gDy), TSize(gFrameW, gFrameH - gViewOff));
	if (!gHaveFrame) frame = TRect(0, 0, 0, 0);
	TRect parts[4];
	parts[0] = TRect(0, 0, gScreen.iWidth, frame.iTl.iY);                           // above
	parts[1] = TRect(0, frame.iBr.iY, gScreen.iWidth, gScreen.iHeight);             // below
	parts[2] = TRect(0, frame.iTl.iY, frame.iTl.iX, frame.iBr.iY);                  // left
	parts[3] = TRect(frame.iBr.iX, frame.iTl.iY, gScreen.iWidth, frame.iBr.iY);     // right
	if (!gHaveFrame) parts[0] = TRect(TPoint(0, 0), gScreen);
	for (TInt i = 0; i < 4; i++) {
		TRect r = parts[i];
		r.Intersection(aClip);
		if (!r.IsEmpty()) gGc->DrawRect(r);
	}
}

// Draw the finished frame.  Used per frame (aRedraw false) and from a redraw event (aRedraw true).
static void BlitFrame(TBool aRedraw, const TRect &aClip)
{
	if (gHaveFrame) {
		TInt h = gFrameH - gViewOff;
		if (h > gScreen.iHeight - gDy) h = gScreen.iHeight - gDy;
		gGc->BitBlt(TPoint(gDx, gDy), gBmp, TRect(0, gViewOff, gFrameW, gViewOff + h));
	}
	if (aRedraw) FillBorders(aClip);
}

static void GcPaint(TBool aAll)
{
	(void)aAll;
	// Per frame: ONE BitBlt of the whole visible frame, no clear.  A window that is drawn outside a redraw
	// cycle gives no guarantee that the pixels not redrawn still hold the previous frame (version 1.1 assumed
	// they did, and on the netBook the picture came out partly blank).  The blit covers every pixel the game
	// owns, so nothing needs to persist; the cost is the copy, which the 1.0 test showed is affordable.
	gGc->Activate(gWin);
	BlitFrame(EFalse, TRect(TPoint(0, 0), gScreen));
	gGc->Deactivate();
}

static void HandleRedraw()
{
	TWsRedrawEvent r;
	gWs.GetRedraw(r);
	if (r.Handle() != (TUint32)&gWin) return;
	gGc->Activate(gWin);
	gWin.BeginRedraw(r.Rect());
	BlitFrame(ETrue, r.Rect());
	gWin.EndRedraw();
	gGc->Deactivate();
	gWs.Flush();
}

static int MapScan(const TKeyEvent &k)
{
	return k.iScanCode;
}

// Drain every pending window-server event without blocking.
extern "C" int nkw_pump(void)
{
	if (!gOpen) return 0;
	int n = 0;
	for (;;) {
		Arm();
		if (gRdStat != KRequestPending) {
			User::WaitForRequest(gRdStat);        // this request's own signal only (the sound driver has its own)
			gRdPending = EFalse;
			HandleRedraw();
			n++;
			continue;
		}
		if (gEvStat != KRequestPending) {
			User::WaitForRequest(gEvStat);
			gEvPending = EFalse;
			TWsEvent e;
			gWs.GetEvent(e);
			n++;
			switch (e.Type()) {
			case EEventKeyDown: {
				int sc = MapScan(*e.Key());
				gMods = e.Key()->iModifiers;
				if (sc >= 0 && sc < NKS_MAX) gHeld[sc] = 1;
				Enqueue(sc, 1, 0);
				break; }
			case EEventKeyUp: {
				int sc = MapScan(*e.Key());
				gMods = e.Key()->iModifiers;
				if (sc >= 0 && sc < NKS_MAX) gHeld[sc] = 0;
				Enqueue(sc, 0, 0);
				break; }
			case EEventKey: {
				// character event: scan = -1 marks "text"
				const TKeyEvent &k = *e.Key();
				gMods = k.iModifiers;
				Enqueue(-1, 1, (int)k.iCode);
				break; }
			case EEventFocusLost:
				Mem::FillZ(gHeld, sizeof(gHeld));
				break;
			default: break;
			}
			continue;
		}
		break;
	}
	return n;
}

extern "C" int nkw_next_key(struct nkw_key *k)
{
	if (gQh == gQt) return 0;
	*k = gQ[gQh];
	gQh = (gQh + 1) % KQ;
	return 1;
}

extern "C" int nkw_scan_down(int scan)
{
	return (scan >= 0 && scan < NKS_MAX) ? gHeld[scan] : 0;
}

extern "C" void nkw_clear_keys(void)
{
	gQh = gQt = 0;
	Mem::FillZ(gHeld, sizeof(gHeld));
}

// ---------------------------------------------------------------- init
static void InitL()
{
	User::LeaveIfError(RFbsSession::Connect());
	gFbs = ETrue;
	User::LeaveIfError(gWs.Connect());
	gGroupP = new(ELeave) RWindowGroup(gWs);
	gWinP = new(ELeave) RWindow(gWs);
	gDev = new(ELeave) CWsScreenDevice(gWs);
	User::LeaveIfError(gDev->Construct());
	gScreen = gDev->SizeInPixels();
	User::LeaveIfError(gDev->CreateContext(gGc));
	User::LeaveIfError(gGroup.Construct((TUint32)&gGroup, ETrue));
	gGroup.SetName(_L("NewKind"));
	gGroup.SetOrdinalPosition(0);
	User::LeaveIfError(gWin.Construct(gGroup, (TUint32)&gWin));
	gWin.SetExtent(TPoint(0, 0), gScreen);
	gWin.SetBackgroundColor(KRgbBlack);
	gWin.Activate();
	gWs.Flush();
}

extern "C" int nkw_open(int *w, int *h)
{
	if (!gCleanup) gCleanup = CTrapCleanup::New();
	TRAPD(err, InitL());
	if (err != KErrNone) return -1;
	gOpen = ETrue;
	*w = gScreen.iWidth;
	*h = gScreen.iHeight;
	Mem::FillZ(gHeld, sizeof(gHeld));
	for (TInt i = 0; i < 256; i++) { gPal[i] = KRgbBlack; gMap[i] = 0; }
	// paint black inside a redraw cycle so the window server treats it as valid
	gGc->Activate(gWin);
	gWin.BeginRedraw();
	gGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
	gGc->SetBrushColor(KRgbBlack);
	gGc->SetPenStyle(CGraphicsContext::ENullPen);
	gGc->DrawRect(TRect(TPoint(0, 0), gScreen));
	gWin.EndRedraw();
	gGc->Deactivate();
	gWs.Flush();
	return 0;
}

extern "C" void nkw_close(void)
{
	if (!gOpen) return;
	if (gEvPending) { gWs.EventReadyCancel(); User::WaitForRequest(gEvStat); gEvPending = EFalse; }
	if (gRdPending) { gWs.RedrawReadyCancel(); User::WaitForRequest(gRdStat); gRdPending = EFalse; }
	delete gBmp; gBmp = 0;
	delete gGc; gGc = 0;
	if (gWinP) { gWin.Close(); delete gWinP; gWinP = 0; }
	if (gGroupP) { gGroup.Close(); delete gGroupP; gGroupP = 0; }
	delete gDev; gDev = 0;
	gWs.Close();
	if (gFbs) { RFbsSession::Disconnect(); gFbs = EFalse; }
	gOpen = EFalse;
}

// The game palette is a 256 entry RGB table; the window bitmap is EColor256 (the
// fixed EPOC 6x6x6-ish colour cube), so each game colour is mapped once, here, to
// the nearest EColor256 index with TRgb::Color256().
extern "C" void nkw_palette(const unsigned char *rgb)
{
	for (TInt i = 0; i < 256; i++) {
		gPal[i] = TRgb(rgb[i*3], rgb[i*3+1], rgb[i*3+2]);
		gMap[i] = (TUint8)gPal[i].Color256();
	}
}

extern "C" void nkw_set_frame_size(int w, int h, int dx, int dy)
{
	if (!gOpen) return;
	if (gBmp && (gFrameW != w || gFrameH != h)) { delete gBmp; gBmp = 0; }
	if (!gBmp) {
		gBmp = new CFbsBitmap;
		if (!gBmp || gBmp->Create(TSize(w, h), EColor256) != KErrNone) { delete gBmp; gBmp = 0; return; }
	}
	gFrameW = w; gFrameH = h; gDx = dx; gDy = dy;
}

extern "C" void nkw_set_view_offset(int off) { gViewOff = off; }

extern "C" void nkw_present(const unsigned char *frame, int stride, int w, int h, int dx, int dy)
{
	if (!gOpen) return;
	if (!gBmp || gFrameW != w || gFrameH != h) nkw_set_frame_size(w, h, dx, dy);
	if (!gBmp) return;
	gDx = dx; gDy = dy;
	// convert the indexed frame straight into the bitmap's pixel memory
	TUint8 *dst = (TUint8 *)gBmp->DataAddress();
	TInt dstride = CFbsBitmap::ScanLineLength(w, EColor256);
	if ((w & 3) || (stride & 3) || ((TUint32)frame & 3) || (dstride & 3) || ((TUint32)dst & 3)) return;   // the 4-pixel loop below needs word alignment
	const TUint8 *map = gMap;
	// Convert the whole frame, four pixels per word.  (1.1 skipped unchanged words; that is what 1.0 proved
	// correct on the machine we are not repeating: the saving was about a fifth of a ship frame, and a stale
	// word anywhere shows as a smear.)
	TInt words = w / 4;
	for (TInt y = 0; y < h; y++) {
		const TUint32 *s = (const TUint32 *)(frame + y * stride);
		TUint32 *d = (TUint32 *)(dst + y * dstride);
		for (TInt x = 0; x < words; x++) {
			TUint32 v = s[x];
			d[x] = (TUint32)map[v & 0xFF] | ((TUint32)map[(v >> 8) & 0xFF] << 8)
				| ((TUint32)map[(v >> 16) & 0xFF] << 16) | ((TUint32)map[v >> 24] << 24);
		}
	}
	gHaveFrame = ETrue;
	// One path, always: activate, one BitBlt of the whole visible frame, deactivate.  No BeginRedraw/EndRedraw
	// here (1.1 used them for border repaints and that left parts of the window blank on the netBook).  The
	// strips outside the picture are black from window creation (SetBackgroundColor) and are repainted by the
	// redraw event handler if the window server ever invalidates them.
	GcPaint(EFalse);
	gWs.Flush();
}

extern "C" void nkw_clear_screen(int index)
{
	(void)index;
	gHaveFrame = EFalse;
	gBordersDone = EFalse;     // the next nkw_present repaints everything once
}

extern "C" void nkw_sleep_ms(int ms)
{
	if (ms > 0) User::After(ms * 1000);
}

extern "C" unsigned int nkw_ms(void)
{
	return (unsigned int)(User::TickCount() * 1000u / 64u);   // tick = 1/64 s on EPOC
}

extern "C" void nkw_beep(int hz, int ms)
{
	(void)hz; (void)ms;
}

// ---------------------------------------------------------------- misc
extern "C" void nkw_exe_dir(char *buf, int len)
{
	TFileName f = RProcess().FileName();
	TInt slash = f.LocateReverse('\\');
	TPtrC dp = f.Left(slash + 1);
	int i, n = dp.Length();
	if (n > len - 1) n = len - 1;
	for (i = 0; i < n; i++) {
		char c = (char)dp[i];
		buf[i] = (c == '\\') ? '/' : c;
	}
	buf[n] = 0;
}

// Fatal error: show text in an info-style dialog-free way: draw into the window with a bitmap font
// is overkill; use the window server's built-in text via the GC and wait for a key.
extern "C" void nkw_fatal(const char *msg)
{
	if (!gOpen) return;
	CFont *f = 0;
	if (gDev->GetNearestFontInPixels(f, TFontSpec(_L("Swiss"), 14)) != KErrNone || !f) return;
	gGc->Activate(gWin);
	gWin.BeginRedraw();
	gGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
	gGc->SetBrushColor(KRgbBlack);
	gGc->SetPenStyle(CGraphicsContext::ESolidPen);
	gGc->DrawRect(TRect(TPoint(0, 0), gScreen));
	gGc->UseFont(f);
	gGc->SetPenColor(KRgbWhite);
	TPtrC p((const TText *)msg, User::StringLength((const TText *)msg));
	gGc->DrawText(p, TPoint(20, 40));
	gGc->DrawText(_L("Press any key to exit."), TPoint(20, 70));
	gGc->DiscardFont();
	gWin.EndRedraw();
	gGc->Deactivate();
	gWs.Flush();
	gDev->ReleaseFont(f);
	// wait for a key press
	for (;;) {
		Arm();
		if (gRdStat == KRequestPending && gEvStat == KRequestPending) { User::After(50000); continue; }
		if (gRdStat != KRequestPending) { User::WaitForRequest(gRdStat); gRdPending = EFalse; HandleRedraw(); continue; }
		if (gEvStat != KRequestPending) {
			User::WaitForRequest(gEvStat);
			gEvPending = EFalse;
			TWsEvent e; gWs.GetEvent(e);
			if (e.Type() == EEventKey) break;
		}
	}
}
