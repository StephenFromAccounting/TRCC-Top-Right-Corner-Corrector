// hpsys - sound, equaliser, display and Night Shift helper for TRCC. No driver: the equaliser uses macOS's own
// Core Audio taps (14.2+).
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
typedef void *id;
typedef void *SEL;
typedef unsigned int U;
static id (*cls)(const char *);
static SEL (*sel)(const char *);
static void *snd, *ca;
#define M0(o, s) ((id(*)(id, SEL))snd)((id)(o), sel(s))
#define M1(o, s, a) ((id(*)(id, SEL, id))snd)((id)(o), sel(s), (id)(a))
#define M2(o, s, a, b) ((id(*)(id, SEL, id, id))snd)((id)(o), sel(s), (id)(a), (id)(b))
#define N(o) ((long (*)(id, SEL))snd)((id)(o), sel("count"))
#define AT(o, i) ((id(*)(id, SEL, long))snd)((id)(o), sel("objectAtIndex:"), (long)(i))
#define UTF8(o) (((const char *(*)(id, SEL))snd)((id)(o), sel("UTF8String")))

static id S(const char *c) {
  return M1(cls("NSString"), "stringWithUTF8String:", c);
}

static id Nb(int b) {
  return ((id(*)(id, SEL, signed char))snd)(cls("NSNumber"), sel("numberWithBool:"), (signed char)b);
}

static id Nu(U v) {
  return ((id(*)(id, SEL, U))snd)(cls("NSNumber"), sel("numberWithUnsignedInt:"), v);
}

typedef struct {
  U sel, scope, el;
} Pa;

static int (*gs)(U, const Pa *, U, const void *, U *), (*gd)(U, const Pa *, U, const void *, U *, void *),
    (*sd)(U, const Pa *, U, const void *, U, const void *), (*settable)(U, const Pa *, unsigned char *);
static unsigned char (*has)(U, const Pa *);

enum { GLOB = 'glob', OUT = 'outp', IN = 'inpt' };

static void audio(void) {
  ca = dlopen("/System/Library/Frameworks/CoreAudio.framework/CoreAudio", RTLD_NOW | RTLD_GLOBAL);
  dlopen("/System/Library/Frameworks/AudioToolbox.framework/AudioToolbox", RTLD_NOW | RTLD_GLOBAL);
  if (!ca) exit(1);
  gs = dlsym(ca, "AudioObjectGetPropertyDataSize");
  gd = dlsym(ca, "AudioObjectGetPropertyData");
  sd = dlsym(ca, "AudioObjectSetPropertyData");
  settable = dlsym(ca, "AudioObjectIsPropertySettable");
  has = dlsym(ca, "AudioObjectHasProperty");
  if (!gs || !gd || !sd || !settable || !has) exit(1);
}

static U dflt(int in) {
  Pa p = {in ? 'dIn ' : 'dOut', GLOB, 0};
  U d = 0, z = 4;
  gd(1, &p, 0, 0, &z, &d);
  return d;
}

static int canset(U d, Pa p) {
  unsigned char w = 0;
  return has(d, &p) && !settable(d, &p, &w) && w;
}

static float getf(U d, Pa p) {
  float f = -1;
  U z = 4;
  return gd(d, &p, 0, 0, &z, &f) ? -1 : f;
}

// the same "virtual main" volume and balance macOS's own slider moves; plain channel volumes when a device has no
// virtual one
static float vol(U d, U sc, int *w) {
  Pa v = {'vmvc', sc, 0}, m = {'volm', sc, 0}, c = {'volm', sc, 1};
  if (has(d, &v)) {
    *w = canset(d, v);
    return getf(d, v);
  }
  if (has(d, &m)) {
    *w = canset(d, m);
    return getf(d, m);
  }
  *w = canset(d, c);
  return has(d, &c) ? getf(d, c) : -1;
}

static int setvol(U d, U sc, float f) {
  Pa v = {'vmvc', sc, 0}, m = {'volm', sc, 0};
  if (canset(d, v)) return sd(d, &v, 0, 0, 4, &f);
  if (canset(d, m)) return sd(d, &m, 0, 0, 4, &f);
  int ok = 0;
  for (U i = 1; i < 3; i++) {
    Pa c = {'volm', sc, i};
    if (canset(d, c) && !sd(d, &c, 0, 0, 4, &f)) ok = 1;
  }
  return !ok;
}

static void name(id s) {
  const char *t = s ? UTF8(s) : "";
  for (; t && *t; t++) putchar(*t == '\t' || *t == '\n' || *t == '\r' ? ' ' : *t);
}

static id strp(U d, U s) {
  Pa p = {s, GLOB, 0};
  id v = 0;
  U z = sizeof v;
  return gd(d, &p, 0, 0, &z, &v) ? 0 : v;
}

static int list(void) {
  U o = dflt(0), n = dflt(1), z = 0, ids[128], mu = 0;
  int w = 0;
  float f = vol(o, OUT, &w);
  printf("vol\t%.3f\t%d\n", f < 0 ? 0 : f, w);
  Pa m = {'mute', OUT, 0};
  z = 4;
  int hm = has(o, &m);
  if (hm) gd(o, &m, 0, 0, &z, &mu);
  printf("mute\t%s\t%d\n", mu ? "on" : "off", canset(o, m));
  Pa b = {'vmbc', OUT, 0};
  f = has(o, &b) ? getf(o, b) : -1;
  printf("bal\t%.3f\t%d\n", f < 0 ? .5 : f, canset(o, b));
  if (n) {
    f = vol(n, IN, &w);
    printf("invol\t%.3f\t%d\n", f < 0 ? 0 : f, w);
  }
  Pa l = {'dev#', GLOB, 0};
  if (gs(1, &l, 0, 0, &z) || z > sizeof ids || gd(1, &l, 0, 0, &z, ids)) return 1;
  for (U k = 0; k < z / 4; k++) {
    Pa h = {'hidn', GLOB, 0}, t = {'tran', GLOB, 0};
    U hd = 0, tr = 0, q = 4;
    if (has(ids[k], &h)) gd(ids[k], &h, 0, 0, &q, &hd);
    if (hd) continue;
    q = 4;
    gd(ids[k], &t, 0, 0, &q, &tr);
    id nm = strp(ids[k], 'lnam');
    if (nm && (!strncmp(UTF8(nm), "TRCC", 4) || !strncmp(UTF8(nm), "HP Connect", 10))) continue;
    for (int in = 0; in < 2; in++) {
      Pa st = {'stm#', in ? IN : OUT, 0};
      U s = 0;
      if (gs(ids[k], &st, 0, 0, &s) || !s) continue;
      printf("%s\t%u\t%d\t%s\t", in ? "in" : "out", ids[k], ids[k] == (in ? n : o),
             tr == 'bltn'                   ? "built"
             : tr == 'blue' || tr == 'blea' ? "bt"
             : tr == 'hdmi' || tr == 'dprt' ? "screen"
             : tr == 'usb '                 ? "usb"
                                            : "other");
      name(nm);
      putchar('\n');
    }
  }
  return 0;
}

// ---------------------------------------------------------------- equaliser
typedef struct {
  float b0, b1, b2, a1, a2;
} Bq;

typedef struct {
  Bq f[16];
  int n;
  float gain, l, r;
  int need;
} Cfg;

static Cfg cf[2];
static atomic_int cur;
static float zs[2][16][2];
static atomic_int heard;
static atomic_int passing;
static atomic_long quiet;
static double rate = 48000;

static Bq mkq(char t, double f, double g, double q) {
  if (f > rate * .45) f = rate * .45;
  if (f < 10) f = 10;
  if (q < .1) q = .1;
  double A = pow(10, g / 40), w = 2 * M_PI * f / rate, c = cos(w), al = sin(w) / (2 * q), b0, b1, b2, a0, a1, a2,
         k = 2 * sqrt(A) * al;
  if (t == 'l') {
    b0 = A * ((A + 1) - (A - 1) * c + k);
    b1 = 2 * A * ((A - 1) - (A + 1) * c);
    b2 = A * ((A + 1) - (A - 1) * c - k);
    a0 = (A + 1) + (A - 1) * c + k;
    a1 = -2 * ((A - 1) + (A + 1) * c);
    a2 = (A + 1) + (A - 1) * c - k;
  } else if (t == 'h') {
    b0 = A * ((A + 1) + (A - 1) * c + k);
    b1 = -2 * A * ((A - 1) + (A + 1) * c);
    b2 = A * ((A + 1) + (A - 1) * c - k);
    a0 = (A + 1) - (A - 1) * c + k;
    a1 = 2 * ((A - 1) - (A + 1) * c);
    a2 = (A + 1) - (A - 1) * c - k;
  } else {
    b0 = 1 + al * A;
    b1 = -2 * c;
    b2 = 1 - al * A;
    a0 = 1 + al / A;
    a1 = -2 * c;
    a2 = 1 - al / A;
  }
  Bq r = {(float)(b0 / a0), (float)(b1 / a0), (float)(b2 / a0), (float)(a1 / a0), (float)(a2 / a0)};
  return r;
}

static double lim(double v, double a, double b) {
  return v != v ? 0 : v < a ? a : v > b ? b : v;
}

static int load(const char *fn) {
  FILE *f = fopen(fn, "r");
  Cfg c;
  memset(&c, 0, sizeof c);
  c.gain = c.l = c.r = 1;
  char b[512], mode[16] = "advanced";
  int on = 0;
  double pre = 0, boost = 0, bal = 0, ba[3] = {0}, g[10] = {0};

  struct {
    char t;
    double f, g, q;
  } x[10];

  int nx = 0;
  while (f && fgets(b, sizeof b, f)) {
    sscanf(b, "on %d", &on);
    sscanf(b, "mode %15s", mode);
    sscanf(b, "preamp %lf", &pre);
    sscanf(b, "boost %lf", &boost);
    sscanf(b, "bal %lf", &bal);
    sscanf(b, "basic %lf %lf %lf", ba, ba + 1, ba + 2);
    sscanf(b, "bands %lf %lf %lf %lf %lf %lf %lf %lf %lf %lf", g, g + 1, g + 2, g + 3, g + 4, g + 5, g + 6, g + 7,
           g + 8, g + 9);
    if (nx < 10 && sscanf(b, "f %c %lf %lf %lf", &x[nx].t, &x[nx].f, &x[nx].g, &x[nx].q) == 4) nx++;
  }
  if (f) fclose(f);
  if (on) {
    static const double fr[] = {32, 64, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
#define ADD(t, fq, gn, q)                                                                                              \
  do {                                                                                                                 \
    double v_ = lim(gn, -24, 24);                                                                                      \
    if (fabs(v_) > .04 && c.n < 16) c.f[c.n++] = mkq(t, fq, v_, q);                                                    \
  } while (0)
    if (!strcmp(mode, "basic")) {
      ADD('l', 150, ba[0], .7);
      ADD('p', 1000, ba[1], .6);
      ADD('h', 4500, ba[2], .7);
    } else if (!strcmp(mode, "expert"))
      for (int i = 0; i < nx; i++) ADD(x[i].t, x[i].f, x[i].g, x[i].q);
    else
      for (int i = 0; i < 10; i++) ADD('p', fr[i], g[i], 1.41);
    c.gain *= (float)pow(10, lim(pre, -24, 24) / 20);
  }
  c.gain *= (float)(1 + lim(boost, 0, 100) / 100);
  bal = lim(bal, -1, 1);
  if (bal > 0)
    c.l = (float)(1 - bal);
  else
    c.r = (float)(1 + bal);
  c.need = c.n > 0 || fabsf(c.gain - 1) > .004f || c.l < .999f || c.r < .999f;
  int nw = !atomic_load(&cur);
  cf[nw] = c;
  atomic_store(&cur, nw);
  return c.need;
}

static inline float soft(float x) {
  float a = fabsf(x);
  if (a <= .85f) return x;
  float y = .85f + .15f * tanhf((a - .85f) / .15f);
  return x < 0 ? -y : y;
}

static void dsp(float *l, float *r) {
  const Cfg *c = &cf[atomic_load_explicit(&cur, memory_order_relaxed)];
  float v[2] = {*l * c->gain, *r * c->gain};
  for (int k = 0; k < 2; k++)
    for (int i = 0; i < c->n; i++) {
      const Bq *q = &c->f[i];
      float *z = zs[k][i], o = q->b0 * v[k] + z[0];
      z[0] = q->b1 * v[k] - q->a1 * o + z[1];
      z[1] = q->b2 * v[k] - q->a2 * o;
      if (o != o || fabsf(o) > 64) {
        o = 0;
        z[0] = z[1] = 0;
      }
      v[k] = o;
    }
  *l = soft(v[0] * c->l);
  *r = soft(v[1] * c->r);
}

typedef struct {
  U ch, size;
  void *data;
} Buf;

typedef struct {
  U n;
  Buf b[1];
} Bl;

static int io(U d, const void *a, const Bl *in, const void *b, Bl *out, const void *c, void *x) {
  (void)d;
  (void)a;
  (void)b;
  (void)c;
  (void)x;
  if (!out) return 0;
  for (U i = 0; i < out->n; i++)
    if (out->b[i].data) memset(out->b[i].data, 0, out->b[i].size);
  if (!in || !in->n) return 0;
  const Buf *t = &in->b[in->n - 1];
  const float *s = t->data;
  U ch = t->ch ? t->ch : 1;
  if (!s) return 0;
  U fr = t->size / 4 / ch;
  int any = 0;
  for (U i = 0; i < fr * ch && !any; i++) any = s[i] != 0;
  if (any) {
    atomic_store(&heard, 1);
    atomic_store(&quiet, 0);
  } else
    atomic_fetch_add(&quiet, (long)fr);
  if (!atomic_load(&passing)) return 0;
  if (!out->n || !out->b[0].data) return 0;
  float *o0 = out->b[0].data;
  U oc = out->b[0].ch ? out->b[0].ch : 1, of = out->b[0].size / 4 / oc;
  float *o1 = oc > 1 ? o0 + 1 : out->n > 1 && out->b[1].data ? (float *)out->b[1].data : 0;
  U st1 = oc > 1 ? oc : out->n > 1 && out->b[1].ch ? out->b[1].ch : 1;
  if (of < fr) fr = of;
  for (U i = 0; i < fr; i++) {
    float l = s[i * ch], r = ch > 1 ? s[i * ch + 1] : l;
    dsp(&l, &r);
    if (o1) {
      o0[i * oc] = l;
      o1[i * st1] = r;
    } else
      o0[i * oc] = (l + r) * .5f;
  }
  return 0;
}

static U tap, agg;
static void *proc;
static char sfile[1100];
static char sl[64];

static void state(const char *s) {
  if (!strcmp(s, sl)) return;
  snprintf(sl, 64, "%s", s);
  FILE *f = fopen(sfile, "w");
  if (f) {
    fprintf(f, "%s\n", s);
    fclose(f);
  }
}

static void down(void) {
  int (*sp)(U, void *) = dlsym(ca, "AudioDeviceStop"), (*di)(U, void *) = dlsym(ca, "AudioDeviceDestroyIOProcID"),
                    (*da)(U) = dlsym(ca, "AudioHardwareDestroyAggregateDevice"),
                    (*dt)(U) = dlsym(ca, "AudioHardwareDestroyProcessTap");
  if (proc) {
    sp(agg, proc);
    di(agg, proc);
    proc = 0;
  }
  if (agg) {
    da(agg);
    agg = 0;
  }
  if (tap) {
    dt(tap);
    tap = 0;
  }
  atomic_store(&passing, 0);
  atomic_store(&heard, 0);
  atomic_store(&quiet, 0);
}

// muted=0 only listens, so if macOS gives us silence (no permission) your sound is never touched
static const char *up(U dev, int muted) {
  id pool = M0(M0(cls("NSAutoreleasePool"), "alloc"), "init");
  const char *err = 0;
  int (*ct)(id, U *) = dlsym(ca, "AudioHardwareCreateProcessTap"),
                  (*cg)(id, U *) = dlsym(ca, "AudioHardwareCreateAggregateDevice"),
                  (*ci)(U, void *, void *, void **) = dlsym(ca, "AudioDeviceCreateIOProcID"),
                  (*go)(U, void *) = dlsym(ca, "AudioDeviceStart");
  id K = cls("CATapDescription");
  if (!ct || !cg || !ci || !go || !K) {
    M0(pool, "drain");
    return "error This version of macOS can't run the equaliser.";
  }
  pid_t me = getpid();
  U self = 0, z = 4;
  Pa tp = {'id2p', GLOB, 0};
  gd(1, &tp, sizeof me, &me, &z, &self);
  id ex = M0(cls("NSMutableArray"), "array");
  if (self)
    M1(ex, "addObject:", Nu(self));
  else if (muted) {
    M0(pool, "drain");
    return "error macOS didn't register the equaliser.";
  }
  id t = M1(M0(K, "alloc"), "initStereoGlobalTapButExcludeProcesses:", ex);
  M1(t, "setName:", S("TRCC"));
  ((void (*)(id, SEL, signed char))snd)(
      t,
      sel(((signed char (*)(id, SEL, SEL))snd)(t, sel("respondsToSelector:"), sel("setPrivate:")) ? "setPrivate:"
                                                                                                  : "setPrivateTap:"),
      1);
  ((void (*)(id, SEL, long))snd)(t, sel("setMuteBehavior:"), muted ? 2 : 0);
  id uu = M0(M0(t, "UUID"), "UUIDString"), ou = strp(dev, 'uid ');
  if (!ou || ct(t, &tap) || !tap) {
    tap = 0;
    err = "error macOS refused the equaliser.";
    goto end;
  }
  {
    id sub = M0(cls("NSMutableDictionary"), "dictionary"), tl = M0(cls("NSMutableDictionary"), "dictionary"),
       d = M0(cls("NSMutableDictionary"), "dictionary");
    M2(sub, "setObject:forKey:", ou, S("uid"));
    M2(tl, "setObject:forKey:", uu, S("uid"));
    M2(tl, "setObject:forKey:", Nb(1), S("drift"));
    M2(d, "setObject:forKey:", S("TRCC sound"), S("name"));
    M2(d, "setObject:forKey:", M1(S("local.hp.connect.eq."), "stringByAppendingString:", uu), S("uid"));
    M2(d, "setObject:forKey:", ou, S("master"));
    M2(d, "setObject:forKey:", Nb(1), S("private"));
    M2(d, "setObject:forKey:", Nb(0), S("stacked"));
    M2(d, "setObject:forKey:", Nb(1), S("tapautostart"));
    M2(d, "setObject:forKey:", M1(cls("NSArray"), "arrayWithObject:", sub), S("subdevices"));
    M2(d, "setObject:forKey:", M1(cls("NSArray"), "arrayWithObject:", tl), S("taps"));
    if (cg(d, &agg) || !agg) {
      agg = 0;
      err = "error macOS refused the equaliser.";
      goto end;
    }
  }
  if (ci(agg, (void *)io, 0, &proc) || !proc) {
    proc = 0;
    err = "error The sound card didn't start the equaliser.";
    goto end;
  }
  atomic_store(&passing, muted);
  if (go(agg, proc)) err = "error The sound card didn't start the equaliser.";
end:
  M0(t, "release");
  if (ou) M0(ou, "release");
  M0(pool, "drain");
  if (err) down();
  return err;
} // both used to be left behind at every start

static volatile sig_atomic_t bye;

static void onsig(int s) {
  (void)s;
  bye = 1;
}

static double getrate(U d) {
  Pa p = {'nsrt', GLOB, 0};
  double r = 0;
  U z = 8;
  return gd(d, &p, 0, 0, &z, &r) || r < 8000 ? 48000 : r;
}

static int busy(U d) {
  (void)d;
  Pa l = {'prs#', GLOB, 0}, r = {'piro', GLOB, 0}, t = {'id2p', GLOB, 0};
  U ids[256], z = sizeof ids, me = 0, q = 4;
  pid_t pid = getpid();
  gd(1, &t, sizeof pid, &pid, &q, &me);
  if (gd(1, &l, 0, 0, &z, ids)) return 0;
  for (U i = 0; i < z / 4; i++) {
    U v = 0;
    q = 4;
    if (ids[i] != me && !gd(ids[i], &r, 0, 0, &q, &v) && v) return 1;
  }
  return 0;
}

extern int proc_listallpids(void *, int);
extern int proc_name(int, void *, U);

static int eqmac(void) {
  static int p[4096];
  int n = proc_listallpids(p, sizeof p);
  if (n > 4096) n = 4096;
  for (int i = 0; i < n; i++) {
    char b[64] = "";
    proc_name(p[i], b, sizeof b);
    if (!strcmp(b, "eqMac")) return 1;
  }
  return 0;
}

static int eq(const char *fn) {
  int other = 0;
  snprintf(sfile, sizeof sfile, "%s.state", fn);
  signal(SIGTERM, onsig);
  signal(SIGINT, onsig);
  long lm = -1;
  int need = 0, tick = 0, wait = 0, stage = 0;
  U dev = 0;
  double t0 = 0;
  sl[0] = 0;
  state("idle");
  for (; !bye && getppid() != 1; usleep(100000), tick++) {
    FILE *f = fopen(fn, "r");
    long h = 5381;
    int c;
    if (f) {
      while ((c = fgetc(f)) != EOF) h = h * 33 + c;
      fclose(f);
    }
    if (h != lm) {
      lm = h;
      need = load(fn);
      if (stage == 3) stage = 0;
    }
    if (tick % 10 == 0) other = eqmac();
    if (!need || other) {
      if (stage) {
        down();
        stage = 0;
      }
      state("idle");
      continue;
    }
    U d = dflt(0);
    if ((stage == 1 || stage == 2) && (d != dev || (tick % 5 == 0 && fabs(getrate(d) - rate) > 1))) {
      down();
      stage = 0;
    }
    if (!d) {
      state("idle");
      continue;
    }
    if (stage == 0) {
      dev = d;
      rate = getrate(d);
      load(fn);
      memset(zs, 0, sizeof zs);
      const char *e = up(d, 0);
      if (e) {
        state(e);
        stage = 3;
        wait = 100;
        continue;
      }
      stage = 1;
      t0 = tick;
      state("waiting");
    } else if (stage == 1) {
      if (atomic_load(&heard)) {
        down();
        const char *e = up(d, 1);
        if (e) {
          state(e);
          stage = 3;
          wait = 100;
          continue;
        }
        stage = 2;
        state("on");
      } else if (busy(d) && tick - t0 > 80)
        state("silent");
      else if (!busy(d)) {
        t0 = tick;
      }
    } else if (stage == 2) {
      if (atomic_load(&quiet) > (long)(rate * 20)) {
        down();
        stage = 0;
      }
    } // 20 s of silence: go back to listening only
    else if (--wait <= 0)
      stage = 0;
  }
  down();
  state("idle");
  return 0;
}

// self-check used while building: runs the filter maths on a sine wave
static int selftest(const char *fn, double hz) {
  load(fn);
  double mi = 0, mo = 0;
  for (int i = 0; i < 48000; i++) {
    float l = (float)(.1 * sin(2 * M_PI * hz * i / rate)), r = l, o = l;
    dsp(&l, &r);
    if (i > 24000) {
      mi += o * o;
      mo += l * l;
    }
  }
  printf("%.2f\n", 10 * log10(mo / mi));
  return 0;
}

// ---------------------------------------------------------------- display
static void *fw(const char *p) {
  char b[200];
  snprintf(b, 200, "/System/Library/%s", p);
  return dlopen(b, RTLD_NOW | RTLD_GLOBAL);
}

typedef struct {
  signed char active, enabled, sun;
  int mode;

  struct {
    int h, m;
  } a, b;

  unsigned long long f;
  signed char av;
} Bl2;

static id night(void) {
  fw("PrivateFrameworks/CoreBrightness.framework/CoreBrightness");
  id K = cls("CBBlueLightClient");
  if (!K) return 0;
  if (((signed char (*)(id, SEL, SEL))snd)(K, sel("respondsToSelector:"), sel("supportsBlueLightReduction")) &&
      !((signed char (*)(id, SEL))snd)(K, sel("supportsBlueLightReduction")))
    return 0;
  return M0(M0(K, "alloc"), "init");
}

static int disp(int n, char **a) {
  void *cg = fw("Frameworks/CoreGraphics.framework/CoreGraphics"),
       *ds = fw("PrivateFrameworks/DisplayServices.framework/DisplayServices"),
       *sl_ = fw("PrivateFrameworks/SkyLight.framework/SkyLight");
  if (!cg) return 1;
  U d = ((U(*)(void))dlsym(cg, "CGMainDisplayID"))();
  int (*gb)(U, float *) = ds ? dlsym(ds, "DisplayServicesGetBrightness") : 0,
                     (*sb)(U, float) = ds ? dlsym(ds, "DisplayServicesSetBrightness") : 0;
  signed char (*cb)(U) = ds ? dlsym(ds, "DisplayServicesCanChangeBrightness") : 0;
  id (*all)(U, id) = dlsym(cg, "CGDisplayCopyAllDisplayModes"), (*now)(U) = dlsym(cg, "CGDisplayCopyDisplayMode");
  size_t (*W)(id) = dlsym(cg, "CGDisplayModeGetWidth"), (*H)(id) = dlsym(cg, "CGDisplayModeGetHeight");
  double (*Hz)(id) = dlsym(cg, "CGDisplayModeGetRefreshRate");
  unsigned char (*ok)(id) = dlsym(cg, "CGDisplayModeIsUsableForDesktopGUI");
  int (*dm)(void) = sl_ ? dlsym(sl_, "SLSGetAppearanceThemeLegacy") : 0;
  void (*sm)(int) = sl_ ? dlsym(sl_, "SLSSetAppearanceThemeLegacy") : 0;
  const char *c = a[1], *x = n > 2 ? a[2] : "";
  if (!strcmp(c, "disp")) {
    float f = -1;
    int g = gb ? gb(d, &f) : 1;
    if (!g && f >= 0 && f <= 1.01) printf("bright\t%.3f\t%d\n", f, sb && (!cb || cb(d)));
    if (dm && sm) printf("dark\t%s\n", dm() ? "on" : "off");
    id nc = night();
    if (nc) {
      char raw[96] = {0};
      ((signed char (*)(id, SEL, void *))snd)(nc, sel("getBlueLightStatus:"), raw);
      float s = 0;
      ((signed char (*)(id, SEL, float *))snd)(nc, sel("getStrength:"), &s);
      printf("night\t%s\t%.3f\n", ((Bl2 *)raw)->enabled ? "on" : "off", s);
    }
    id l = all(d, 0), m = now(d);
    char seen[128][24];
    int k = 0;
    for (long i = 0; l && m && i < N(l); i++) {
      id q = AT(l, i);
      if (!ok(q)) continue;
      char b[24];
      snprintf(b, 24, "%zux%zu", W(q), H(q));
      int s = 0;
      for (int j = 0; j < k; j++) s |= !strcmp(b, seen[j]);
      if (s || k >= 128) continue;
      strcpy(seen[k++], b);
      printf("mode\t%s\t%d\n", b, W(q) == W(m) && H(q) == H(m));
    }
    return 0;
  }
  if (!strcmp(c, "bright")) return !sb || sb(d, (float)lim(atof(x), 0, 1));
  if (!strcmp(c, "dark")) {
    if (!sm) return 1;
    sm(!strcmp(x, "on"));
    usleep(200000);
    return 0;
  }
  if (!strcmp(c, "night")) {
    id nc = night();
    if (!nc) return 1;
    if (n > 3)
      ((signed char (*)(id, SEL, float, signed char))snd)(nc, sel("setStrength:commit:"), (float)lim(atof(a[3]), 0, 1),
                                                          1);
    return !((signed char (*)(id, SEL, signed char))snd)(nc, sel("setEnabled:"), !strcmp(x, "on"));
  }
  if (!strcmp(c, "mode")) {
    size_t w = 0, h = 0;
    if (sscanf(x, "%zux%zu", &w, &h) != 2) return 1;
    id l = all(d, 0), b = 0;
    double best = -1;
    for (long i = 0; l && i < N(l); i++) {
      id q = AT(l, i);
      if (ok(q) && W(q) == w && H(q) == h && Hz(q) > best) {
        best = Hz(q);
        b = q;
      }
    }
    if (!b) return 1;
    void *cfg = 0;
    if (((int (*)(void **))dlsym(cg, "CGBeginDisplayConfiguration"))(&cfg)) return 1;
    if (((int (*)(void *, U, id, id))dlsym(cg, "CGConfigureDisplayWithDisplayMode"))(cfg, d, b, 0)) {
      ((int (*)(void *))dlsym(cg, "CGCancelDisplayConfiguration"))(cfg);
      return 1;
    }
    return ((int (*)(void *, U))dlsym(cg, "CGCompleteDisplayConfiguration"))(cfg, 2);
  }
  return 1;
}

int main(int n, char **a) {
  if (n > 3 && !strcmp(a[1], "selftest")) return selftest(a[2], atof(a[3]));
  void *o = dlopen("/usr/lib/libobjc.A.dylib", RTLD_NOW);
  if (!o || n < 2) return 1;
  dlopen("/System/Library/Frameworks/Foundation.framework/Foundation", RTLD_NOW | RTLD_GLOBAL);
  cls = dlsym(o, "objc_getClass");
  sel = dlsym(o, "sel_registerName");
  snd = dlsym(o, "objc_msgSend");
  const char *c = a[1], *x = n > 2 ? a[2] : "";
  if (!strcmp(c, "eq")) {
    audio();
    return n > 2 ? eq(x) : 1;
  }
  M0(M0(cls("NSAutoreleasePool"), "alloc"), "init");
  if (strstr(" disp bright dark night mode ", c) && strlen(c) > 3) return disp(n, a);
  audio();
  U d = dflt(0);
  if (!strcmp(c, "audio")) return list();
  if (!strcmp(c, "vol")) {
    float f = (float)lim(atof(x), 0, 1);
    Pa m = {'mute', OUT, 0};
    U z = 0;
    if (f > 0 && canset(d, m)) sd(d, &m, 0, 0, 4, &z);
    return setvol(d, OUT, f);
  }
  if (!strcmp(c, "invol")) return setvol(dflt(1), IN, (float)lim(atof(x), 0, 1));
  if (!strcmp(c, "mute")) {
    Pa m = {'mute', OUT, 0};
    U v = !strcmp(x, "on");
    return !canset(d, m) || sd(d, &m, 0, 0, 4, &v);
  }
  if (!strcmp(c, "bal")) {
    Pa b = {'vmbc', OUT, 0};
    float f = (float)lim(atof(x), 0, 1);
    return !canset(d, b) || sd(d, &b, 0, 0, 4, &f);
  }
  if (!strcmp(c, "out") || !strcmp(c, "in")) {
    U v = (U)strtoul(x, 0, 10);
    Pa p = {!strcmp(c, "in") ? 'dIn ' : 'dOut', GLOB, 0}, y = {'sOut', GLOB, 0};
    int e = sd(1, &p, 0, 0, 4, &v);
    if (!strcmp(c, "out")) sd(1, &y, 0, 0, 4, &v);
    return e;
  }
  return 1;
}
