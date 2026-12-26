// hpmedia - what's playing, and play/pause/next/back. From 15.4 macOS only answers its own programs, so perl loads this
// (the method published by ungive/mediaremote-adapter).
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
typedef void *id;
typedef void *SEL;
static void *mr, *o;
static id (*cls)(const char *);
static SEL (*sel)(const char *);
static void *snd;
extern void *dispatch_queue_create(const char *, void *);
extern void *dispatch_semaphore_create(long);
extern long dispatch_semaphore_wait(void *, unsigned long long);
extern long dispatch_semaphore_signal(void *);
extern unsigned long long dispatch_time(unsigned long long, long long);
#define M0(x, s) ((id(*)(id, SEL))snd)((id)(x), sel(s))
#define M1(x, s, a) ((id(*)(id, SEL, id))snd)((id)(x), sel(s), (id)(a))

static int init(void) {
  mr = dlopen("/System/Library/PrivateFrameworks/MediaRemote.framework/MediaRemote", RTLD_NOW);
  o = dlopen("/usr/lib/libobjc.A.dylib", RTLD_NOW);
  dlopen("/System/Library/Frameworks/Foundation.framework/Foundation", RTLD_NOW);
  if (!mr || !o) return 0;
  cls = dlsym(o, "objc_getClass");
  sel = dlsym(o, "sel_registerName");
  snd = dlsym(o, "objc_msgSend");
  M0(M0(cls("NSAutoreleasePool"), "alloc"), "init");
  return 1;
}

static id S(const char *c) {
  return M1(cls("NSString"), "stringWithUTF8String:", c);
}

static void field(id d, const char *k) {
  char b[96];
  snprintf(b, 96, "kMRMediaRemoteNowPlayingInfo%s", k);
  id v = M1(d, "objectForKey:", S(b));
  const char *t = v ? ((const char *(*)(id, SEL))snd)(M0(v, "description"), sel("UTF8String")) : "";
  for (; t && *t; t++) putchar(*t == '\t' || *t == '\n' || *t == '\r' ? ' ' : *t);
}

static void info(int art) {
  if (!init()) return;
  void (*g)(void *, void (^)(id)) = dlsym(mr, "MRMediaRemoteGetNowPlayingInfo");
  if (!g) return;
  void *q = dispatch_queue_create("hp", 0), *s = dispatch_semaphore_create(0);
  g(q, ^(id d) {
    if (d) {
      if (art) {
        id v = M1(d, "objectForKey:", S("kMRMediaRemoteNowPlayingInfoArtworkData"));
        long n = v ? ((long (*)(id, SEL))snd)(v, sel("length")) : 0;
        if (n > 0 && n < 900000) {
          id b = ((id(*)(id, SEL, unsigned long))snd)(v, sel("base64EncodedStringWithOptions:"), 0);
          fputs(((const char *(*)(id, SEL))snd)(b, sel("UTF8String")), stdout);
        }
      } else {
        const char *k[] = {"Title", "Artist", "Album", "PlaybackRate", "ElapsedTime", "Duration"};
        for (int i = 0; i < 6; i++) {
          field(d, k[i]);
          putchar(i < 5 ? '\t' : '\n');
        }
      }
      fflush(stdout);
    }
    dispatch_semaphore_signal(s);
  });
  dispatch_semaphore_wait(s, dispatch_time(0, 2000000000LL));
}

void hp_get(void *a, void *b) {
  (void)a;
  (void)b;
  info(0);
}

void hp_art(void *a, void *b) {
  (void)a;
  (void)b;
  info(1);
}

static void cmd(int c) {
  if (!init()) return;
  unsigned char (*f)(int, id) = dlsym(mr, "MRMediaRemoteSendCommand");
  if (f) f(c, 0);
  usleep(250000);
}

void hp_toggle(void *a, void *b) {
  (void)a;
  (void)b;
  cmd(2);
}

void hp_next(void *a, void *b) {
  (void)a;
  (void)b;
  cmd(4);
}

void hp_prev(void *a, void *b) {
  (void)a;
  (void)b;
  cmd(5);
}
