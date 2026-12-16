#pragma once
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
typedef int TInt; typedef unsigned int TUint; typedef unsigned char TUint8; typedef short TInt16; typedef unsigned int TUint32; typedef int TBool;
#define ETrue 1
#define EFalse 0
#define KErrNone 0
#define KErrNotFound (-1)
#define KRequestPending 0x80000001
#define _L(x) x
#define KAlawSilence 0x55
enum { EFileRead = 0, EFileWrite = 0x200, EFileShareAny = 2, ESeekStart = 0, ESeekEnd = 2 };
struct TRequestStatus { int v; TRequestStatus() : v(KRequestPending) {} bool operator!=(int x) const { return v != x; } int operator=(int x) { v = x; return x; } };
struct TChar { int c; TChar(int x) : c(x) {} };
struct TDes8 { TUint8 *p; void Append(const TDes8 &) {} int len, max; TDes8(TUint8 *b, int l, int m) : p(b), len(l), max(m) {} void Zero() { len = 0; } int Length() const { return len; } int MaxLength() const { return max; } void Append(TChar c) { if (len < max) p[len++] = (TUint8) c.c; } };
typedef TDes8 TPtr8;
template<int N> struct TBuf8 : TDes8 { TUint8 b[N]; TBuf8() : TDes8(b, 0, N) {} void Format(const char *, ...) {} };
#define _L8(x) x
struct TPtrC8 { const TUint8 *p; int len; TPtrC8(const TUint8 *b, int l) : p(b), len(l) {} };
struct TFileName : TDes8 { TUint8 b[300]; TFileName() : TDes8(b, 0, 299) {} operator const char *() { b[len] = 0; return (const char *) b; } };
struct RFs { int Connect() { return 0; } void Close() {} };
struct RFile { FILE *f; RFile() : f(0) {}
  int Write(const TDes8 &) { return 0; }
  int Open(RFs &, TFileName &n, int) { char b[300]; strcpy(b, (const char *) n); for (char *q = b; *q; q++) if (*q == 0x5c) *q = 0x2f; f = fopen(b, "rb"); return f ? 0 : -1; }
  int Size(int &s) { long c = ftell(f); fseek(f, 0, SEEK_END); s = ftell(f); fseek(f, c, SEEK_SET); return 0; }
  int Read(int pos, TPtr8 &d, int n) { fseek(f, pos, SEEK_SET); int r = (int) fread(d.p, 1, n, f); d.len = r; return 0; }
  int Read(TPtr8 &d, int n) { int r = (int) fread(d.p, 1, n, f); d.len = r; return 0; }
  void Seek(int, int &z) { fseek(f, z, SEEK_SET); }
  int Create(RFs &, TFileName &n, int) { return -1; }
  void Close() { if (f) fclose(f); f = 0; } };
struct User { static void *Alloc(int n) { return malloc(n); } static void Free(void *p) { free(p); }
  static int LoadLogicalDevice(const char *) { return 0; } static void WaitForRequest(TRequestStatus &) {} };

struct Mem { static void Copy(void *d, const void *s, int n) { memcpy(d, s, n); } };
