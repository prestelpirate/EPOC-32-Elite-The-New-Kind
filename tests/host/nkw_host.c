/*
 * Host (Linux) stand-in for epoc/epocwin.cpp, used only to test the game core
 * and the graphics layer off the Psion: no window, scripted key presses, PPM/PNG
 * dumps of the frame, and timing.  Not part of the EPOC build.
 *
 *   NK_SCRIPT   comma separated "frame:key" presses, e.g. "10:N,60:SPACE,200:1"
 *   NK_FRAMES   run this many presented frames, then exit
 *   NK_DUMP     dump frame N as /tmp/nk_frame_<N>.ppm for each N in this list
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "nkwin.h"

static unsigned char pal[768];
static int lowest[32]; static int seen[32];
static int frames = 0, maxframes = 600;
static unsigned char held[NKS_MAX + 8];
static struct nkw_key q[64]; static int qh, qt;
static const char *script;
static int dumplist[64], ndump;
static unsigned long long t0;

static unsigned long long nowns(void){ struct timespec ts; clock_gettime(CLOCK_MONOTONIC,&ts); return ts.tv_sec*1000000000ULL+ts.tv_nsec; }
static unsigned fake_ms = 0;
unsigned int nkw_ms(void){ return fake_ms; }
int nk_host_idle;
/* fake clock: sleeping advances time; presenting a frame does not. A key wait (20 ms sleeps) also advances the
 * script's virtual time so scripted key presses fire on screens that block for input. */
void nkw_sleep_ms(int ms){ fake_ms += ms; nk_host_idle++; if (nk_host_idle > 100000000) exit(2); }
static void parse(void);
static void host_init(void);
int nkw_open(int *w,int *h){ *w=640; *h=480; t0=nowns(); host_init(); return 0; }
void nkw_close(void){ if (getenv("NK_LOWEST")) { int i; for (i = 0; i < 32; i++) if (seen[i]) fprintf(stderr, "screen %2d: lowest content row %d (%d frames)\n", i, lowest[i], seen[i]); } unsigned long long t=nowns()-t0; fprintf(stderr,"host: %d frames in %.3f s = %.1f fps (render+logic, no display)\n",frames,t/1e9,frames/(t/1e9)); }
void nkw_palette(const unsigned char *p){ memcpy(pal,p,768); }
void nkw_set_frame_size(int w,int h,int dx,int dy){}
void nkw_set_view_offset(int o){}
void nkw_set_trace_path(const char *p){}
void nkw_clear_screen(int i){}
void nkw_beep(int a,int b){}
void nkw_exe_dir(char *b,int l){ strncpy(b, getenv("NK_DIR")?getenv("NK_DIR"):"./", l); }
void nkw_fatal(const char *m){ fprintf(stderr,"FATAL: %s\n",m); exit(1); }
int nkw_scan_down(int s){ return (s>=0&&s<NKS_MAX)?held[s]:0; }
void nkw_clear_keys(void){ qh=qt=0; memset(held,0,sizeof held); }
int nkw_next_key(struct nkw_key *k){ if(qh==qt) return 0; *k=q[qh]; qh=(qh+1)%64; return 1; }
static void push(int scan,int down,int ch){ q[qt].scan=scan;q[qt].down=down;q[qt].ch=ch;q[qt].mods=0; qt=(qt+1)%64; }
static int scanof(const char *n){
  if(!strcmp(n,"SPACE")) return NKS_SPACE; if(!strcmp(n,"ENTER")) return NKS_ENTER;
  if(!strcmp(n,"UP")) return NKS_UP; if(!strcmp(n,"DOWN")) return NKS_DOWN;
  if(!strcmp(n,"LEFT")) return NKS_LEFT; if(!strcmp(n,"RIGHT")) return NKS_RIGHT;
  if(!strcmp(n,"ESC")) return NKS_ESCAPE; if(!strcmp(n,"MINUS")) return 0x82;
  if(!strcmp(n,"CTRLQ")) return 0x1000; if(!strcmp(n,"HELP")) return 0x1001;
  if(!strcmp(n,"COMMA")) return NKS_COMMA; if(!strcmp(n,"STOP")) return NKS_STOP;
  return (unsigned char)n[0];
}
/* each scripted entry: press at frame F, release at F+hold (hold from "F:KEY:H", default 2) */
struct ev { int f; int scan; int down; };
static struct ev evs[512]; static int nev;
static void parse(void){
  char *s=getenv("NK_SCRIPT"); if(!s) return; s=strdup(s);
  for(char *t=strtok(s,","); t; t=strtok(NULL,",")){
    int f,h=2; char key[16]; if(sscanf(t,"%d:%15[^:]:%d",&f,key,&h)<2) continue;
    int sc=scanof(key); evs[nev++]=(struct ev){f,sc,1}; evs[nev++]=(struct ev){f+h,sc,0};
  }
}
static int pump_calls;
static void host_init(void){ parse(); char *d=getenv("NK_DUMP"); if(d){ d=strdup(d); for(char *t=strtok(d,",");t;t=strtok(NULL,",")) dumplist[ndump++]=atoi(t);} if(getenv("NK_FRAMES")) maxframes=atoi(getenv("NK_FRAMES")); }
int nkw_pump(void){
  pump_calls++;
  int n=0;
  int vt = frames + (int)(fake_ms / 75);   /* virtual time in 75 ms frame units */
  for(int i=0;i<nev;i++) if(evs[i].f>=0 && evs[i].f<=vt){
     evs[i].f=-1; if(evs[i].scan<NKS_MAX) held[evs[i].scan]=evs[i].down; push(evs[i].scan,evs[i].down,0);
     if(evs[i].down && evs[i].scan>=32 && evs[i].scan<127) push(-1,1,evs[i].scan|0x20);
     if(evs[i].down && evs[i].scan==NKS_ENTER) push(-1,1,13);
     if(evs[i].down && evs[i].scan==0x1000) push(-1,1,17);
     if(evs[i].down && evs[i].scan==0x1001) push(-1,1,63);
     n++; }
  return n;
}
static void dump(const unsigned char *f,int stride,int w,int h,int off,int fr){
  char nm[64]; sprintf(nm,"/tmp/nk_frame_%d.ppm",fr); FILE *o=fopen(nm,"wb"); fprintf(o,"P6\n%d %d\n255\n",w,h-off);
  for(int y=off;y<h;y++) for(int x=0;x<w;x++){ int c=f[y*stride+x]; fputc(pal[c*3],o);fputc(pal[c*3+1],o);fputc(pal[c*3+2],o);} fclose(o);
}
static unsigned char prevf[512*514]; static long dirty_px, dirty_rows, tot_px, nframes_d;
void nkw_present(const unsigned char *f,int stride,int w,int h,int dx,int dy){
  if (getenv("NK_DIRTY") && frames >= atoi(getenv("NK_DIRTY"))) { int y,x; for (y=0;y<h;y++){ int ch=0; for(x=0;x<w;x++) if (f[y*stride+x]!=prevf[y*512+x]) { dirty_px++; ch=1; } dirty_rows+=ch; } tot_px+=w*h; nframes_d++; memcpy(prevf,f,sizeof prevf); if (nframes_d%200==0) fprintf(stderr,"dirty: %.1f%% of pixels, %.1f%% of rows (avg over %ld frames)\n",100.0*dirty_px/tot_px,100.0*dirty_rows/(nframes_d*(double)h),nframes_d); }
  { extern int current_screen; extern int docked; int sc = current_screen & 31; int y, x, lo = -1; for (y = 383; y >= 1 && lo < 0; y--) for (x = 1; x < 511; x++) if (f[y*stride+x]) { lo = y; break; } if (lo > lowest[sc]) lowest[sc] = lo; seen[sc]++; }
  extern int nk_get_view_offset(void);
  frames++;
  static int calls; calls++;
  for(int i=0;i<ndump;i++) if(dumplist[i]==frames) dump(f,stride,w,h,nk_get_view_offset(),frames);
  if (getenv("NK_DUMP_ALL") && calls >= atoi(getenv("NK_DUMP_ALL")) && calls < atoi(getenv("NK_DUMP_ALL")) + 40) dump(f,stride,w,h,nk_get_view_offset(),1000+calls);
  if(frames>=maxframes){ nkw_close(); { extern void prof_report(void) __attribute__((weak)); if(prof_report) prof_report(); } exit(0); }
}

/* host stand-in for epoc/epocsnd.cpp: counts what the game asks for */
int nks_open(void){ return 0; }
void nks_close(void){}
static int nks_n; static char nks_names[64][64];
int nks_load_effect(const char *p){ FILE *f=fopen(p,"rb"); if(!f){ fprintf(stderr,"MISSING sound file %s\n",p); return -1;} fclose(f); strncpy(nks_names[nks_n],p,63); return nks_n++; }
int nks_load_stream(const char *p){ FILE *f=fopen(p,"rb"); if(!f){ fprintf(stderr,"MISSING sound file %s\n",p); return -1;} fclose(f); strncpy(nks_names[nks_n],p,63); return 1000+nks_n++; }
void nks_play(int h,int v,int l){ if (getenv("NK_SOUNDLOG")) fprintf(stderr,"play %d vol %d loop %d\n",h,v,l); }
void nks_stop_stream(void){ if (getenv("NK_SOUNDLOG")) fprintf(stderr,"stop music\n"); }
void nks_set_volume(int a,int b){}
void nks_pump(void){}

