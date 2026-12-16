#pragma once
#include <e32base.h>
enum TSoundVolume { EVolumeNone, EVolumeSoft, EVolumeMedium, EVolumeLoud };
struct TSoundConfigV01 { int iVolume; int iAlawBufferSize; };
struct TSoundConfig { TSoundConfigV01 c; TSoundConfigV01 &operator()() { return c; } };
/* the fake device records every block handed to PlayAlawData and completes it at once */
extern unsigned char fake_out[1 << 22]; extern int fake_out_len; extern int fake_blocks;
struct RDevSound { int Open() { return 0; } void Close() {} void Config(TSoundConfig &) {} int SetConfig(TSoundConfig &) { return 0; }
  int PreparePlayAlawBuffer() { return 0; } void FlushPlayBuffer() {} void PlayCancel() {}
  void PlayAlawData(TRequestStatus &st, const TPtrC8 &d) { if (fake_out_len + d.len <= (int) sizeof fake_out) { memcpy(fake_out + fake_out_len, d.p, d.len); fake_out_len += d.len; } fake_blocks++; st.v = 0; } };
