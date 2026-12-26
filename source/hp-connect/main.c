#include <fcntl.h>
// Top Right Corner Corrector (TRCC, called TRCC until 3.5) - quick settings for Wi-Fi, Bluetooth, sound and display plus a full settings window. The pages are web
// views; the work is done by engine.sh.
#include <dlfcn.h>
#include <pthread.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include <sys/wait.h>
#include <unistd.h>
#include <mach-o/dyld.h>
#include <limits.h>
typedef void *id;
typedef void *SEL;

typedef struct {
  double x, y, w, h;
} Rect;

typedef struct {
  double w, h;
} Size;

extern char **environ;
static id (*cls)(const char *);
static SEL (*sel)(const char *);
static void *send_, *stret_;
static id (*mkcls)(id, const char *, size_t);
static void (*regcls)(id);
static signed char (*addm)(id, SEL, void *, const char *);
static id (*getproto)(const char *);
static signed char (*addproto)(id, id);
static id (*poolpush)(void);
static void (*poolpop)(id);
#define M0(o, s) ((id(*)(id, SEL))send_)((id)(o), sel(s))
#define M1(o, s, a) ((id(*)(id, SEL, id))send_)((id)(o), sel(s), (id)(a))
#define M2(o, s, a, b) ((id(*)(id, SEL, id, id))send_)((id)(o), sel(s), (id)(a), (id)(b))
#define M3(o, s, a, b, c) ((id(*)(id, SEL, id, id, id))send_)((id)(o), sel(s), (id)(a), (id)(b), (id)(c))
#define MB(o, s, b) ((void (*)(id, SEL, signed char))send_)((id)(o), sel(s), (b))
#define ML(o, s, n) ((void (*)(id, SEL, long))send_)((id)(o), sel(s), (n))
#define ISB(o, s) (((signed char (*)(id, SEL))send_)((id)(o), sel(s)))
#define RECT(o, s) (((Rect(*)(id, SEL))stret_)((id)(o), sel(s)))
#define UTF8(o) (((const char *(*)(id, SEL))send_)((id)(o), sel("UTF8String")))
#define NAME "TRCC"
#define NOTE "local.hp.connect.show"
#define WIDTH 332.0

static id S(const char *c) {
  return M1(cls("NSString"), "stringWithUTF8String:", c);
}

static void accent(id w);
static id app, win, web, del_, item, fx, cfg, dragK, sws[9], swebs[9];
static int fitted[9];
static char res[PATH_MAX];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static double want = 220, hidden_at;

static double now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
}

// the last 120 things the app did, for the debugging window. Passwords and what was typed are never kept.
static struct {
  char t[12], cmd[24], out[200];
  int code, ms;
} lg[120];

static int lgn;
static pthread_mutex_t lgm = PTHREAD_MUTEX_INITIALIZER;

static void note(const char *cmd, int code, int ms, const char *out) {
  if (!strcmp(cmd, "password") || !strcmp(cmd, "syart")) out = "(hidden)";
  pthread_mutex_lock(&lgm);
  int k = lgn++ % 120;
  time_t n = time(0);
  struct tm tm;
  localtime_r(&n, &tm);
  strftime(lg[k].t, 12, "%H:%M:%S", &tm);
  snprintf(lg[k].cmd, 24, "%s", cmd);
  lg[k].code = code;
  lg[k].ms = ms;
  snprintf(lg[k].out, 200, "%s", out ? out : "");
  for (char *c = lg[k].out; *c; c++)
    if (*c == '\n' || *c == '\t') *c = ' ';
  for (int e = (int)strlen(lg[k].out); e > 0 && (lg[k].out[e - 1] & 0xC0) == 0x80 && e > 195;) lg[k].out[--e] = 0;
  pthread_mutex_unlock(&lgm);
}

static char *run_(const char *cmd, const char *in, int *code);
#ifndef POSIX_SPAWN_CLOEXEC_DEFAULT
#define POSIX_SPAWN_CLOEXEC_DEFAULT 0
#endif
// Every helper gets only the files it is handed. Without this, one that stays open (the equaliser) could keep another
// one's pipe from ever finishing.
static int launch(pid_t *p, char *const *av, posix_spawn_file_actions_t *f) {
  posix_spawnattr_t a;
  sigset_t s;
  posix_spawnattr_init(&a);
  sigemptyset(&s);
  sigaddset(&s, SIGPIPE);
  posix_spawnattr_setsigdefault(&a, &s);
  posix_spawnattr_setflags(&a, POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_CLOEXEC_DEFAULT);
  posix_spawn_file_actions_t n;
  if (!f) {
    posix_spawn_file_actions_init(&n);
    for (int i = 0; i < 3; i++) posix_spawn_file_actions_addopen(&n, i, "/dev/null", i ? O_WRONLY : O_RDONLY, 0);
  }
  int r = posix_spawn(p, av[0], f ? f : &n, &a, av, environ);
  if (!f) posix_spawn_file_actions_destroy(&n);
  posix_spawnattr_destroy(&a);
  return r;
}

static char *run(const char *cmd, const char *in, int *code) {
  double t = now();
  char *o = run_(cmd, in, code);
  if (strcmp(cmd, "watch") || *code) note(cmd, *code, (int)((now() - t) * 1000), o);
  return o;
}

static char *run_(const char *cmd, const char *in, int *code) {
  char eng[PATH_MAX + 16];
  snprintf(eng, sizeof eng, "%s/engine.sh", res);
  int i[2], o[2];
  *code = 127;
  if (pipe(i)) return strdup("pipe");
  if (pipe(o)) {
    close(i[0]);
    close(i[1]);
    return strdup("pipe");
  }
  posix_spawn_file_actions_t f;
  posix_spawn_file_actions_init(&f);
  posix_spawn_file_actions_adddup2(&f, i[0], 0);
  posix_spawn_file_actions_adddup2(&f, o[1], 1);
  posix_spawn_file_actions_adddup2(&f, o[1], 2);
  posix_spawn_file_actions_addclose(&f, i[1]);
  posix_spawn_file_actions_addclose(&f, o[0]);
  char *av[] = {"/bin/bash", eng, (char *)cmd, 0};
  pid_t p;
  int e = launch(&p, av, &f);
  posix_spawn_file_actions_destroy(&f);
  close(i[0]);
  close(o[1]);
  if (e) {
    close(i[1]);
    close(o[0]);
    return strdup("Could not start the helper.");
  }
  size_t n = strlen(in), w = 0;
  while (w < n) {
    ssize_t k = write(i[1], in + w, n - w);
    if (k <= 0) break;
    w += k;
  }
  close(i[1]);
  size_t cap = 4096, len = 0;
  char *b = malloc(cap);
  ssize_t k;
  while ((k = read(o[0], b + len, cap - len - 1)) > 0) {
    len += k;
    if (cap - len < 1024) b = realloc(b, cap *= 2);
  }
  b[len] = 0;
  close(o[0]);
  int st;
  while (waitpid(p, &st, 0) < 0);
  *code = WIFEXITED(st) ? WEXITSTATUS(st) : 1;
  return b;
}

static void onmain(const char *s, const char *text) {
  id pool = poolpush();
  id t = S(text);
  if (t)
    ((void (*)(id, SEL, SEL, id, signed char))send_)(del_, sel("performSelectorOnMainThread:withObject:waitUntilDone:"),
                                                     sel(s), t, 0);
  poolpop(pool);
}

static char *js(const char *idn, int code, const char *t) {
  char *b = malloc(strlen(t) * 6 + strlen(idn) + 64), *q = b + sprintf(b, "hp.reply(\"%s\",%d,\"", idn, code);
  for (const unsigned char *c = (const unsigned char *)t; *c; c++) {
    if (*c == '"' || *c == '\\') {
      *q++ = '\\';
      *q++ = *c;
    } else if (*c < 32 || *c == '<')
      q += sprintf(q, "\\u%04x", *c);
    else
      *q++ = *c;
  }
  strcpy(q, "\")");
  return b;
}

static void tell(int big, const char *b) {
  if (!big) {
    onmain("eval:", b);
    return;
  }
  char *p = malloc(strlen(b) + 8);
  sprintf(p, "%d|%s", big - 1, b);
  onmain("evalBig:", p);
  free(p);
}

struct job {
  char idn[24], cmd[32];
  char *in;
  int big;
};

static volatile int poke;

static void *worker(void *v) {
  struct job *j = v;
  int code, st = !strcmp(j->cmd, "status"), fast = st;
  {
    char k[48];
    snprintf(k, 48, " %s ", j->cmd);
    if (!strncmp(j->cmd, "bt", 2) || !strncmp(j->cmd, "sy", 2) ||
        strstr(
            " saved info flags flag usage password check save setip setdns renew login eth port proxy setproxy fw "
            "setfw fwapp fwadd vpn vpnadd vpndel vpnon vpnoff share setshare lowdata speed prefs setpref switch claim ",
            k))
      fast = 1;
  }
  if (!fast) pthread_mutex_lock(&lock);
  char *o = run(j->cmd, j->in, &code);
  if (!fast) pthread_mutex_unlock(&lock);
  if (st) onmain("icon:", o);
  if (!strcmp(j->cmd, "bton") || !strcmp(j->cmd, "btoff") || !strcmp(j->cmd, "syeqset") || !strcmp(j->cmd, "symute") ||
      !strcmp(j->cmd, "on") || !strcmp(j->cmd, "off"))
    poke = 1;
  char *b = js(j->idn, code, o);
  tell(j->big, b);
  free(b);
  free(o);
  free(j->in);
  free(j);
  return 0;
}

static int claim;

static void *watcher(void *v) {
  (void)v;
  if (claim) {
    int c;
    free(run("claim", "", &c));
  }
  for (;;) {
    int c;
    pthread_mutex_lock(&lock);
    char *o = run("watch", "", &c);
    pthread_mutex_unlock(&lock);
    free(o);
    if (c == 4) onmain("offer:", "");
    if (c == 3) {
      onmain("eval:", "hp.refresh()");
      onmain("evalBig:", "0|hp.refresh()");
    }
    o = run("status", "", &c);
    onmain("icon:", o);
    free(o);
    sleep(20);
  }
  return 0;
}

// Size to the content, hang under the menu bar icon, and never leave the screen. Points follow the display's own
// scaling.
static char uitheme[8] = "auto", uiicon[8] = "bar";
// Apple's Control Centre icon can't be removed, so an invisible button sits on top of it and opens this popup instead
static id ccwin;
static int redir = 1, ccon;
static Rect ccr;
static double aside;

static void place(void) {
  id bw = redir && ccon ? ccwin : strcmp(uiicon, "dock") ? M0(M0(item, "button"), "window") : 0;
  id sc = bw ? M0(bw, "screen") : 0;
  if (!sc) sc = M0(cls("NSScreen"), "mainScreen");
  if (!sc) return;
  Rect v = RECT(sc, "visibleFrame"), b = {v.x + v.w - WIDTH, v.y + v.h, 0, 0};
  if (bw) b = RECT(bw, "frame");
  double top = v.y + v.h;
  if (b.y > v.y + v.h / 2 && b.y < top) top = b.y;
  top -= 5;
  double w = WIDTH < v.w - 16 ? WIDTH : v.w - 16, h = want, max = top - v.y - 8;
  if (h > max) h = max;
  if (h < 60) h = 60;
  double x = b.x;
  if (x > v.x + v.w - w - 8) x = v.x + v.w - w - 8;
  if (x < v.x + 8) x = v.x + 8;
  Rect r = {(double)(long)x, (double)(long)(top - h), w, h};
  ((void (*)(id, SEL, Rect, signed char))send_)(win, sel("setFrame:display:"), r, 1);
  M0(win, "invalidateShadow");
}

// rounded corners
static void corners(void) {
  double c = 10;
  Size ms = {c * 2 + 1, c * 2 + 1};
  id mask = ((id(*)(id, SEL, Size))send_)(M0(cls("NSImage"), "alloc"), sel("initWithSize:"), ms);
  M0(mask, "lockFocus");
  M0(M0(cls("NSColor"), "blackColor"), "set");
  Rect mr = {0, 0, c * 2 + 1, c * 2 + 1};
  M0(((id(*)(id, SEL, Rect, double, double))send_)(cls("NSBezierPath"),
                                                   sel("bezierPathWithRoundedRect:xRadius:yRadius:"), mr, c, c),
     "fill");
  M0(mask, "unlockFocus");
  Rect cap = {c, c, c, c};
  ((void (*)(id, SEL, Rect))send_)(mask, sel("setCapInsets:"), cap);
  M1(fx, "setMaskImage:", mask);
}

// press and hold on the top bar to move the settings window; double-click to zoom it
static void m_down(id s, SEL c, id ev) {
  (void)c;
  id w = M0(s, "window");
  if (((long (*)(id, SEL))send_)(ev, sel("clickCount")) == 2)
    M1(w, "zoom:", 0);
  else
    M1(w, "performWindowDragWithEvent:", ev);
}

static signed char m_first(id s, SEL c, id ev) {
  (void)s;
  (void)c;
  (void)ev;
  return 1;
}

static void strip(id parent, Rect r, long mask) {
  id v = ((id(*)(id, SEL, Rect))send_)(M0(dragK, "alloc"), sel("initWithFrame:"), r);
  ML(v, "setAutoresizingMask:", mask);
  M1(parent, "addSubview:", v);
}

// Apple's own icons, drawn once by macOS at high resolution and handed to the pages. A name this macOS doesn't have
// falls back to a drawn icon.
static id syms(void) {
  static id js_;
  if (js_) return js_;
  static const char *sp[] = {"wifi=wifi",
                             "wifi2=wifi@0.6",
                             "wifi1=wifi@0.3",
                             "bt=!bluetooth|dot.radiowaves.left.and.right",
                             "v0=speaker.slash.fill",
                             "v1=speaker.wave.1.fill",
                             "v2=speaker.wave.2.fill",
                             "sun=sun.max.fill",
                             "night=!nightshift|moon.fill",
                             "dark=circle.lefthalf.filled|circle.lefthalf.fill",
                             "eq=slider.vertical.3",
                             "mic=mic.fill",
                             "bal=arrow.left.and.right",
                             "boost=speaker.plus.fill|plus.circle.fill",
                             "spk=hifispeaker.fill",
                             "scr=display",
                             "top=pin.fill",
                             "app=power",
                             "dock=dock.rectangle",
                             "no=xmark",
                             "play=play.fill",
                             "pause=pause.fill",
                             "nx=forward.fill",
                             "pv=backward.fill",
                             "vpn=network.badge.shield.half.filled|lock.shield.fill",
                             "gear=gearshape.fill|gear",
                             "back=chevron.left",
                             "yes=checkmark",
                             "cc=switch.2",
                             "bug=ladybug.fill|ant.fill",
                             "chev=chevron.right",
                             "head=headphones",
                             "kb=keyboard.fill|keyboard",
                             "mouse=computermouse.fill|computermouse",
                             "phone=iphone",
                             "pad=gamecontroller.fill",
                             "pc=desktopcomputer",
                             "dev=dot.radiowaves.left.and.right",
                             "add=plus",
                             "files=doc.fill",
                             "more=slider.horizontal.3",
                             "info=info.circle",
                             "net=globe",
                             "share=personalhotspot|square.and.arrow.up",
                             "pie=chart.bar.fill",
                             "fix=stethoscope",
                             "fw=firewall.fill|flame.fill",
                             "eth=cable.connector|network",
                             "speed=gauge.medium|speedometer",
                             "proxy=point.3.connected.trianglepath.dotted|network",
                             "lock=lock.fill",
                             "updn=chevron.up.chevron.down"};
  id o = M0(M0(cls("NSMutableString"), "alloc"), "init"), I = cls("NSImage"), C = cls("NSImageSymbolConfiguration");
  M1(o, "appendString:", S("window.SYMS={"));
  id cf = C ? ((id(*)(id, SEL, double, double))send_)(C, sel("configurationWithPointSize:weight:"), 44, .23) : 0;
  const char *pv = "imageWithPrivateSystemSymbolName:accessibilityDescription:",
             *vv = "imageWithSystemSymbolName:variableValue:accessibilityDescription:";
  int hp = ((signed char (*)(id, SEL, SEL))send_)(I, sel("respondsToSelector:"), sel(pv)),
      hv = ((signed char (*)(id, SEL, SEL))send_)(I, sel("respondsToSelector:"), sel(vv));
  for (size_t i = 0; cf && i < sizeof sp / sizeof *sp; i++) {
    char b[160];
    snprintf(b, 160, "%s", sp[i]);
    char *v = strchr(b, '=');
    *v++ = 0;
    id im = 0;
    char *sv;
    for (char *t = strtok_r(v, "|", &sv); t && !im; t = strtok_r(0, "|", &sv)) {
      char *at = strchr(t, '@');
      if (*t == '!') {
        if (hp) im = M2(I, pv, S(t + 1), 0);
      } else if (at) {
        *at = 0;
        if (hv) im = ((id(*)(id, SEL, id, double, id))send_)(I, sel(vv), S(t), atof(at + 1), 0);
      } else
        im = M2(I, "imageWithSystemSymbolName:accessibilityDescription:", S(t), 0);
    }
    if (im) im = M1(im, "imageWithSymbolConfiguration:", cf);
    id td = im ? M0(im, "TIFFRepresentation") : 0, rp = td ? M1(cls("NSBitmapImageRep"), "imageRepWithData:", td) : 0,
       pd = rp ? ((id(*)(id, SEL, unsigned long, id))send_)(rp, sel("representationUsingType:properties:"), 4,
                                                            M0(cls("NSDictionary"), "dictionary"))
               : 0;
    if (!pd) continue;
    id b6 = ((id(*)(id, SEL, unsigned long))send_)(pd, sel("base64EncodedStringWithOptions:"), 0);
    char h[40];
    snprintf(h, 40, "\"%s\":\"", b);
    M1(o, "appendString:", S(h));
    M1(o, "appendString:", b6);
    M1(o, "appendString:", S("\","));
  }
  M1(o, "appendString:", S("};"));
  return js_ = o;
}

static id page(const char *file, const char *route) {
  char h[PATH_MAX + 20];
  snprintf(h, sizeof h, "%s/%s", res, file);
  id html = ((id(*)(id, SEL, id, unsigned long, id *))send_)(
      cls("NSString"), sel("stringWithContentsOfFile:encoding:error:"), S(h), 4, 0);
  if (!html) return 0;
  html = M2(html, "stringByReplacingOccurrencesOfString:withString:", S("/*SYMS*/"), syms());
  if (route) {
    char b[80];
    snprintf(b, 80, "data-route=\"%s\"", route);
    html = M2(html, "stringByReplacingOccurrencesOfString:withString:", S("data-route=\"\""), S(b));
  }
  return html;
}

static id webview(Rect R) {
  id w = ((id(*)(id, SEL, Rect, id))send_)(M0(cls("WKWebView"), "alloc"), sel("initWithFrame:configuration:"), R, cfg);
  ML(w, "setAutoresizingMask:", 18);
  M2(w, "setValue:forKey:", ((id(*)(id, SEL, signed char))send_)(cls("NSNumber"), sel("numberWithBool:"), 0),
     S("drawsBackground"));
  M1(w, "setNavigationDelegate:", del_);
  return w;
}

static void hide(void);
static void show(int more);
// theme (auto, light, dark), icon placement (bar, both, dock) and always on top, kept in one small file
static char uifile[PATH_MAX];
static int uitop, hid = 1, desk = 1, shows = 15;

static void uisay(id w) {
  if (!w) return;
  char b[96];
  snprintf(b, 96, "hp.ui('%s','%s',%d,%d,%d,%d,%d)", uitheme, uiicon, uitop, redir, hid, desk, shows);
  M2(w, "evaluateJavaScript:completionHandler:", S(b), 0);
}

static void dock(void);
static void ccfind(void);
static void trayset(void);
static void deskset(void);
static void appset(void);

static void uiapply(void) {
  id n = !strcmp(uitheme, "dark")    ? S("NSAppearanceNameDarkAqua")
         : !strcmp(uitheme, "light") ? S("NSAppearanceNameAqua")
                                     : 0;
  M1(app, "setAppearance:", n ? M1(cls("NSAppearance"), "appearanceNamed:", n) : 0);
  if (item) MB(item, "setVisible:", strcmp(uiicon, "dock") != 0 && !(redir && ccon));
  for (int i = 0; i < 9; i++)
    if (sws[i]) {
      ML(sws[i], "setLevel:", uitop ? 3 : 0);
      uisay(swebs[i]);
    }
  dock();
  uisay(web);
}

static void uiload(void) {
  const char *h = getenv("HOME");
  snprintf(uifile, sizeof uifile, "%s/Library/Application Support/HP WiFi/window", h ? h : "");
  FILE *f = fopen(uifile, "r");
  if (!f) return;
  char t[8] = "", i[8] = "";
  int p = 0, m = 0, r = 1, hd = 1, dk = 1, sh = 15;
  if (fscanf(f, "%7s %7s %d %d %d %d %d %d", t, i, &p, &m, &r, &hd, &dk, &sh) >= 3) {
    shows = sh & 15;
    desk = dk != 0;
    redir = r != 0;
    hid = hd != 0;
    if (!strcmp(t, "dark") || !strcmp(t, "light")) strcpy(uitheme, t);
    if (!strcmp(i, "both") || !strcmp(i, "dock")) strcpy(uiicon, i);
    uitop = p != 0;
  }
  fclose(f);
}

static void uiset(const char *b) {
  char k[8] = "", v[8] = "";
  if (sscanf(b, "%7[a-z]\n%7[a-z0-9]", k, v) != 2) return;
  if (!strcmp(k, "theme") && (!strcmp(v, "auto") || !strcmp(v, "light") || !strcmp(v, "dark")))
    strcpy(uitheme, v);
  else if (!strcmp(k, "icon") && (!strcmp(v, "bar") || !strcmp(v, "both") || !strcmp(v, "dock")))
    strcpy(uiicon, v);
  else if (!strcmp(k, "cc"))
    redir = !strcmp(v, "on");
  else if (!strcmp(k, "desk"))
    desk = !strcmp(v, "on");
  else if (!strcmp(k, "show"))
    shows = atoi(v) & 15;
  else if (!strcmp(k, "hid"))
    hid = !strcmp(v, "on");
  else if (!strcmp(k, "top"))
    uitop = !strcmp(v, "on");
  else
    return;
  FILE *f = fopen(uifile, "w");
  if (f) {
    fprintf(f, "%s %s %d 0 %d %d %d %d\n", uitheme, uiicon, uitop, redir, hid, desk, shows);
    fclose(f);
  }
  uiapply();
  ccfind();
  trayset();
  deskset();
  appset();
  poke = 1;
}

// the equaliser runs as its own small process, so if it ever stops your sound simply goes back to normal
static void *eqkeep(void *v) {
  (void)v;
  for (int n = 0; n < 5; n++) {
    char e[PATH_MAX + 8], c[PATH_MAX + 8];
    const char *h = getenv("HOME");
    snprintf(e, sizeof e, "%s/hpsys", res);
    snprintf(c, sizeof c, "%s/Library/Application Support/HP WiFi/eq", h ? h : "");
    char *av[] = {e, "eq", c, 0};
    pid_t p;
    if (launch(&p, av, 0)) return 0;
    int st;
    time_t t = time(0);
    while (waitpid(p, &st, 0) < 0);
    if (time(0) - t > 10) n = -1;
    sleep(3);
  }
  return 0;
}

// Each part has its own window: 0 Wi-Fi, 1 Bluetooth, 2 Sound, 3 Display, 4 Equaliser, 5 VPN, 6 this app. The Dock icon
// shows while any is open.
static int winof(const char *r) {
  if (!strcmp(r, "blue") || !strncmp(r, "bt", 2) || !strncmp(r, "dev:", 4)) return 1;
  if (!strcmp(r, "snd")) return 2;
  if (!strcmp(r, "dsp")) return 3;
  if (!strcmp(r, "syeq")) return 4;
  if (!strcmp(r, "vpn")) return 5;
  if (!strcmp(r, "appx")) return 6;
  if (!strcmp(r, "full")) return 7;
  if (!strcmp(r, "debug")) return 8;
  return 0;
}

// keep a window inside the screen it is on, also after the resolution changes or an old saved position is too big
static void fit(id w) {
  id sc = M0(w, "screen");
  if (!sc) sc = M0(cls("NSScreen"), "mainScreen");
  if (!sc) return;
  Rect v = RECT(sc, "visibleFrame"), f = RECT(w, "frame"), g = f;
  if (g.w > v.w) g.w = v.w;
  if (g.h > v.h) g.h = v.h;
  g.y = f.y + f.h - g.h;
  if (g.x + g.w > v.x + v.w) g.x = v.x + v.w - g.w;
  if (g.x < v.x) g.x = v.x;
  if (g.y < v.y) g.y = v.y;
  if (g.y + g.h > v.y + v.h) g.y = v.y + v.h - g.h;
  g.x = (double)(long)g.x;
  g.y = (double)(long)g.y;
  if (g.x != f.x || g.y != f.y || g.w != f.w || g.h != f.h)
    ((void (*)(id, SEL, Rect, signed char))send_)(w, sel("setFrame:display:"), g, 1);
}

// the page says how tall its content is and the window follows, keeping its top edge still. Taller than the screen: it
// stops there and scrolls.
static void fitw(int k, double h) {
  id w = sws[k];
  if (!w || h < 120 || h > 20000) return;
  id sc = M0(w, "screen");
  if (!sc) sc = M0(cls("NSScreen"), "mainScreen");
  Rect v = RECT(sc, "visibleFrame"), f = RECT(w, "frame"), g = f;
  if (h > v.h - 8) h = (double)(long)(v.h - 8);
  Size lo = {440, h}, hi = {900, h};
  ((void (*)(id, SEL, Size))send_)(w, sel("setContentMinSize:"), lo);
  ((void (*)(id, SEL, Size))send_)(w, sel("setContentMaxSize:"), hi);
  g.h = h;
  g.y = f.y + f.h - h;
  if (g.w > 900) g.w = 900;
  if (g.y < v.y) g.y = v.y;
  double d = g.h - f.h;
  if (d || g.w != f.w || g.y != f.y)
    ((void (*)(id, SEL, Rect, signed char, signed char))send_)(w, sel("setFrame:display:animate:"), g, 1,
                                                               fitted[k] && (d > 6 || d < -6) && ISB(w, "isVisible"));
  if (!fitted[k]) {
    fitted[k] = 1;
    ((void (*)(id, SEL, double))send_)(w, sel("setAlphaValue:"), 1.0);
  }
}

static void m_reveal(id s, SEL c, id a) {
  (void)s;
  (void)c;
  (void)a;
  for (int i = 0; i < 9; i++)
    if (sws[i] && !fitted[i]) {
      fitted[i] = 1;
      ((void (*)(id, SEL, double))send_)(sws[i], sel("setAlphaValue:"), 1.0);
    }
}

static void settings(const char *route) {
  hide();
  char rt[40] = "";
  if (route) {
    size_t k = strspn(route, "abcdefghijklmnopqrstuvwxyz0123456789:-");
    if (k > 30) k = 30;
    memcpy(rt, route, k);
    rt[k] = 0;
  }
  if (!rt[0]) strcpy(rt, "wifi");
  int k = winof(rt);
  id sw = sws[k], sweb = swebs[k];
  ML(app, "setActivationPolicy:", 0);
  if (!sw) {
    static const double hs[] = {760, 600, 460, 340, 570, 360, 420, 760, 700};
    static const char *nm[] = {"Wi-Fi", "Bluetooth",  "Sound",      "Display",  "Equaliser",
                               "VPN",   "Top Right Corner Corrector", "Top Right Corner Corrector", "Debugging"};
    id sc = M0(cls("NSScreen"), "mainScreen");
    Rect v = RECT(sc, "visibleFrame");
    double w = 500, h = hs[k];
    if (h > v.h * .86) h = (double)(long)(v.h * .86);
    Rect R = {0, 0, w, h};
    sw = sws[k] = ((id(*)(id, SEL, Rect, unsigned long, unsigned long, signed char))send_)(
        M0(cls("NSWindow"), "alloc"), sel("initWithContentRect:styleMask:backing:defer:"), R, 1 | 2 | 4 | 8 | 32768, 2,
        0);
    M1(sw, "setTitle:", S(nm[k]));
    MB(sw, "setTitlebarAppearsTransparent:", 1);
    ML(sw, "setTitleVisibility:", 1);
    MB(sw, "setReleasedWhenClosed:", 0);
    M1(sw, "setDelegate:", del_);
    Size lo = {440, 300};
    ((void (*)(id, SEL, Size))send_)(sw, sel("setContentMinSize:"), lo);
    id g = ((id(*)(id, SEL, Rect))send_)(M0(cls("NSVisualEffectView"), "alloc"), sel("initWithFrame:"), R);
    ML(g, "setMaterial:", 12);
    ML(g, "setBlendingMode:", 0);
    ML(g, "setAutoresizingMask:", 18);
    M1(sw, "setContentView:", g);
    sweb = swebs[k] = webview(R);
    M1(g, "addSubview:", sweb);
    strip(g, (Rect){76, h - 34, w - 76 - 48, 34}, 2 | 8); // leaves the Back button on the right clickable
    id html = page("settings.html", rt);
    if (html) M2(sweb, "loadHTMLString:baseURL:", html, 0);
    // step each window down and across a little so they don't open exactly on top of each other
    {
      typedef struct {
        double x, y;
      } Pt;

      Pt p = {(double)(long)(v.x + (v.w - w) / 2 - 90 + k * 34), (double)(long)(v.y + v.h - 40 - k * 26)};
      ((void (*)(id, SEL, Pt))send_)(sw, sel("setFrameTopLeftPoint:"), p);
    }
    ((void (*)(id, SEL, double))send_)(sw, sel("setAlphaValue:"), 0.0);
    ((void (*)(id, SEL, SEL, id, double))send_)(del_, sel("performSelector:withObject:afterDelay:"), sel("reveal:"), 0,
                                                0.7); // shown once it has measured itself
    char an[24];
    snprintf(an, 24, "HPCNwin%d", k);
    M1(sw, "setFrameAutosaveName:", S(an));
  } else {
    char b[64];
    snprintf(b, 64, "hp.go('%s')", rt);
    M2(sweb, "evaluateJavaScript:completionHandler:", S(b), 0);
  }
  fit(sw);
  ML(sw, "setLevel:", uitop ? 3 : 0);
  if (ISB(sw, "isMiniaturized")) M1(sw, "deminiaturize:", 0);
  ML(app, "activateIgnoringOtherApps:", 1);
  M1(sw, "makeKeyAndOrderFront:", 0);
  M1(sw, "makeFirstResponder:", sweb);
}

// send the Mac's own accent colour to the pages
static void accent(id w) {
  if (!w) return;
  id c =
      M1(M0(cls("NSColor"), "controlAccentColor"), "colorUsingColorSpace:", M0(cls("NSColorSpace"), "sRGBColorSpace"));
  if (!c) return;
  int v[3];
  const char *n[] = {"redComponent", "greenComponent", "blueComponent"};
  for (int i = 0; i < 3; i++) {
    double x = ((double (*)(id, SEL))send_)(c, sel(n[i]));
    v[i] = (int)(x * 255 + .5);
    if (v[i] < 0) v[i] = 0;
    if (v[i] > 255) v[i] = 255;
  }
  char b[64];
  snprintf(b, 64, "hp.accent('#%02x%02x%02x')", v[0], v[1], v[2]);
  M2(w, "evaluateJavaScript:completionHandler:", S(b), 0);
}

static void m_loaded(id s, SEL c, id w, id n) {
  (void)s;
  (void)c;
  (void)n;
  accent(w);
  uisay(w);
}

static void m_accent(id s, SEL c, id n) {
  (void)s;
  (void)c;
  (void)n;
  accent(web);
  for (int i = 0; i < 9; i++) accent(swebs[i]);
}

static void light(int on) {
  ((void (*)(id, SEL, SEL, id, double))send_)(del_, sel("performSelector:withObject:afterDelay:"),
                                              sel(on ? "lit:" : "unlit:"), 0, 0.0);
}

static void m_lit(id s, SEL c, id a) {
  (void)s;
  (void)c;
  (void)a;
  MB(M0(item, "button"), "highlight:", ISB(win, "isVisible"));
}

static void m_unlit(id s, SEL c, id a) {
  m_lit(s, c, a);
}

static void hide(void) {
  if (!ISB(win, "isVisible")) return;
  hidden_at = now();
  M1(win, "orderOut:", 0);
  light(0);
}

// The Dock icon belongs to the settings window only. The dropdown never gets one.
static void dock(void) {
  int want_ = 0;
  for (int i = 0; i < 9; i++) want_ |= sws[i] && (ISB(sws[i], "isVisible") || ISB(sws[i], "isMiniaturized"));
  long is = ((long (*)(id, SEL))send_)(app, sel("activationPolicy"));
  int bar = !strcmp(uiicon, "bar");
  if (bar && !want_ && is != 1) ML(app, "setActivationPolicy:", 1);
  if (!bar && is != 0) ML(app, "setActivationPolicy:", 0);
}

static void m_dock(id s, SEL c, id n) {
  (void)s;
  (void)c;
  (void)n;
  dock();
}

static void show(int more) {
  dock();
  accent(web);
  place();
  M1(win, "makeKeyAndOrderFront:", 0);
  M1(win, "makeFirstResponder:", web);
  light(1);
  M2(web, "evaluateJavaScript:completionHandler:", S(more ? "hp.shown(true)" : "hp.shown(false)"), 0);
}

static void m_eval(id s, SEL c, id str) {
  (void)s;
  (void)c;
  M2(web, "evaluateJavaScript:completionHandler:", str, 0);
}

static void m_evalbig(id s, SEL c, id str) {
  (void)s;
  (void)c;
  const char *t = UTF8(str);
  if (!t || *t < '0' || *t > '8' || t[1] != '|' || !swebs[*t - '0']) return;
  M2(swebs[*t - '0'], "evaluateJavaScript:completionHandler:", S(t + 2), 0);
}

static id wifiim;
static int wifion = 1, wifikey;
static void mainim(void);
static void appdraw(void);

static void m_icon(id s, SEL c, id str) {
  (void)s;
  (void)c;
  const char *t = UTF8(str);
  static char last[8];
  if (!t) return;
  char l[3][80] = {{0}};
  for (int i = 0; i < 3 && *t; i++) {
    size_t n = strcspn(t, "\n");
    snprintf(l[i], 80, "%.*s", (int)n, t);
    t += n;
    if (*t) t++;
  }
  int r = atoi(l[2]), lv = strcmp(l[0], "on") ? -1 : !l[1][0] ? 0 : r > -60 ? 3 : r > -72 ? 2 : 1;
  char k[8];
  snprintf(k, 8, "%d", lv);
  if (!strcmp(k, last)) return;
  strcpy(last, k);
  id I = cls("NSImage"), im = 0;
  const char *vs = "imageWithSystemSymbolName:variableValue:accessibilityDescription:";
  if (lv >= 0 && ((signed char (*)(id, SEL, SEL))send_)(I, sel("respondsToSelector:"), sel(vs)))
    im = ((id(*)(id, SEL, id, double, id))send_)(I, sel(vs), S("wifi"), lv / 3.0, S(NAME));
  if (!im)
    im = M2(I, "imageWithSystemSymbolName:accessibilityDescription:", S(lv < 0 ? "wifi.slash" : "wifi"), S(NAME));
  if (im) {
    if (wifiim) M0(wifiim, "release");
    wifiim = M0(im, "retain");
    wifikey = lv + 1;
    mainim();
  }
  wifion = lv >= 0;
  appset();
}

static void m_toggle(id s, SEL c, id x) {
  (void)s;
  (void)c;
  (void)x;
  if (ISB(win, "isVisible")) {
    hide();
    return;
  }
  if (now() - hidden_at < 0.25) return;
  unsigned long m = ((unsigned long (*)(id, SEL))send_)(cls("NSEvent"), sel("modifierFlags"));
  show((m & (1ul << 19)) != 0);
}

// Find Apple's icon: Control Centre draws the clock (the wide one, far right) and its own icon just left of it.
// macOS gives out position and owner without any permission. If it can't be found, TRCC's own icon comes back.
static double num(id d, const char *k) {
  id v = M1(d, "objectForKey:", S(k));
  return v ? ((double (*)(id, SEL))send_)(v, sel("doubleValue")) : 0;
}

#include "tray.h"

static int ccpick(const double *x, const double *w, int n) {
  int clock = -1, best = -1;
  for (int i = 0; i < n; i++)
    if (w[i] > 60 && (clock < 0 || x[i] > x[clock])) clock = i;
  for (int i = 0; i < n; i++)
    if (w[i] >= 20 && w[i] <= 60 && (clock < 0 || x[i] < x[clock]) && (best < 0 || x[i] > x[best])) best = i;
  return best;
}

static void ccfind(void) {
  if (!ccwin) return;
  int ok = 0;
  Rect r = {0, 0, 0, 0};
  if (redir && now() > aside) {
    static id (*wl)(unsigned, unsigned);
    if (!wl) {
      void *cg = dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics", RTLD_NOW);
      if (cg) wl = dlsym(cg, "CGWindowListCopyWindowInfo");
    }
    id ap =
           M0(M1(cls("NSRunningApplication"), "runningApplicationsWithBundleIdentifier:", S("com.apple.controlcenter")),
              "firstObject"),
       l = wl && ap ? wl(1, 0) : 0;
    int pid = ap ? ((int (*)(id, SEL))send_)(ap, sel("processIdentifier")) : 0;
    double x[64], w[64], h[64], y[64];
    int n = 0;
    long c = l ? ((long (*)(id, SEL))send_)(l, sel("count")) : 0;
    for (long i = 0; i < c && n < 64; i++) {
      id d = ((id(*)(id, SEL, long))send_)(l, sel("objectAtIndex:"), i);
      if ((int)num(d, "kCGWindowOwnerPID") != pid || (int)num(d, "kCGWindowLayer") != 25) continue;
      id b = M1(d, "objectForKey:", S("kCGWindowBounds"));
      if (!b) continue;
      double yy = num(b, "Y"), hh = num(b, "Height");
      if (yy < -1 || yy > 4 || hh > 60 || hh < 15) continue;
      x[n] = num(b, "X");
      y[n] = yy;
      w[n] = num(b, "Width");
      h[n++] = hh;
    }
    if (l) M0(l, "release");
    int k = ccpick(x, w, n);
    if (k >= 0) {
      id s0 = M0(M0(cls("NSScreen"), "screens"), "firstObject");
      if (s0) {
        Rect f = RECT(s0, "frame");
        r = (Rect){x[k], f.h - y[k] - h[k], w[k], h[k]};
        ok = 1;
      }
    }
  }
  if (ok && (r.x != ccr.x || r.y != ccr.y || r.w != ccr.w || r.h != ccr.h)) {
    ccr = r;
    ((void (*)(id, SEL, Rect, signed char))send_)(ccwin, sel("setFrame:display:"), r, 1);
  }
  if (ok) {
    if (!ISB(ccwin, "isVisible")) M0(ccwin, "orderFrontRegardless");
  } else if (ISB(ccwin, "isVisible"))
    M1(ccwin, "orderOut:", 0);
  int want_ = ok || (redir && now() <= aside);
  if (want_ != ccon) {
    ccon = want_;
    MB(item, "setVisible:", strcmp(uiicon, "dock") != 0 && !(redir && ccon));
  }
}

static void m_cc(id s, SEL c, id a) {
  (void)s;
  (void)c;
  (void)a;
  ccfind();
  ((void (*)(id, SEL, SEL, id, double))send_)(del_, sel("performSelector:withObject:afterDelay:"), sel("cc:"), 0, 1.5);
}

static void m_toggle(id s, SEL c, id x);

static void m_ccdown(id s, SEL c, id e) {
  (void)s;
  m_toggle(0, c, e);
}

// right-click steps aside for five seconds, so the next click reaches Apple's own Control Centre
static void m_ccright(id s, SEL c, id e) {
  (void)s;
  (void)c;
  (void)e;
  aside = now() + 5;
  hide();
  M1(ccwin, "orderOut:", 0);
}

static signed char m_reopen(id s, SEL c, id a, signed char v) {
  (void)s;
  (void)c;
  (void)a;
  (void)v;
  show(0);
  return 0;
}

static void m_show(id s, SEL c, id n) {
  (void)s;
  (void)c;
  (void)n;
  if (!ISB(win, "isVisible")) show(0);
}

static void m_offer(id s, SEL c, id n) {
  (void)s;
  (void)c;
  (void)n;
  if (ISB(win, "isVisible")) return;
  for (int i = 0; i < 9; i++)
    if (sws[i] && ISB(sws[i], "isKeyWindow")) return;
  settings("wifi");
}

static void m_hide(id s, SEL c, id n) {
  (void)s;
  (void)c;
  if (M0(n, "object") == win) hide();
}

static void m_closing(id s, SEL c, id n) {
  (void)s;
  (void)c;
  for (int i = 0; i < 9; i++)
    if (sws[i] && M0(n, "object") == sws[i]) {
      M2(swebs[i], "evaluateJavaScript:completionHandler:", S("hp.closed()"), 0);
      ((void (*)(id, SEL, SEL, id, double))send_)(del_, sel("performSelector:withObject:afterDelay:"), sel("dock:"), 0,
                                                  0.1);
    }
}

static void m_screen(id s, SEL c, id n) {
  (void)s;
  (void)c;
  (void)n;
  for (int i = 0; i < 9; i++)
    if (sws[i]) fit(sws[i]);
  if (ISB(win, "isVisible")) place();
  deskset();
}

static signed char m_yes(id s, SEL c) {
  (void)s;
  (void)c;
  return 1;
}

static signed char m_no(id s, SEL c, id a) {
  (void)s;
  (void)c;
  (void)a;
  return 0;
}

static pid_t spid;
static int sin_;
static void stream(const char *body, int big);
static void say(const char *t);

static void m_msg(id s, SEL c, id ucc, id msg) {
  (void)s;
  (void)c;
  (void)ucc;
  const char *t = UTF8(M0(M0(msg, "body"), "description"));
  if (!t) return;
  const char *a = strchr(t, '\n');
  if (!a || a - t > 20) return;
  const char *b = strchr(a + 1, '\n');
  if (!b || b - a > 30) return;

  struct job *j = calloc(1, sizeof *j);
  {
    id mw = M0(msg, "webView");
    for (int i = 0; i < 9; i++)
      if (swebs[i] && mw == swebs[i]) j->big = i + 1;
  }

  memcpy(j->idn, t, a - t);
  memcpy(j->cmd, a + 1, b - a - 1);
  for (char *p = j->idn; *p; p++)
    if (*p < '0' || *p > '9') {
      free(j);
      return;
    }
  for (char *p = j->cmd; *p; p++)
    if (*p < 'a' || *p > 'z') {
      free(j);
      return;
    }
  if (!strcmp(j->cmd, "quit")) {
    free(j);
    M1(app, "terminate:", 0);
    return;
  }
  if (!strcmp(j->cmd, "close")) {
    free(j);
    hide();
    return;
  }
  if (!strcmp(j->cmd, "settings")) {
    free(j);
    settings(b + 1);
    return;
  }
  if (!strcmp(j->cmd, "stream")) {
    int g = j->big;
    free(j);
    stream(b + 1, g);
    return;
  }
  if (!strcmp(j->cmd, "say")) {
    free(j);
    say(b + 1);
    return;
  }
  if (!strcmp(j->cmd, "halt")) {
    free(j);
    if (spid) kill(spid, SIGTERM);
    return;
  }
  if (!strcmp(j->cmd, "jserr")) {
    note("page", 1, 0, b + 1);
    free(j);
    return;
  }
  if (!strcmp(j->cmd, "clearlog")) {
    pthread_mutex_lock(&lgm);
    lgn = 0;
    memset(lg, 0, sizeof lg);
    pthread_mutex_unlock(&lgm);
    free(j);
    return;
  }
  if (!strcmp(j->cmd, "dbg")) {
    char *o = malloc(40000);
    int n = 0;
    id bi = M0(cls("NSBundle"), "mainBundle"),
       ve = M1(bi, "objectForInfoDictionaryKey:", S("CFBundleShortVersionString")),
       os = M0(M0(cls("NSProcessInfo"), "processInfo"), "operatingSystemVersionString");
    char sg[PATH_MAX + 40];
    snprintf(sg, sizeof sg, "%s/../_CodeSignature", res);
    n += snprintf(o + n, 40000 - n, "ver\t%s\nmac\t%s\nsigned\t%s\ncc\t%s\t%d,%d\ntray\t%s\n", ve ? UTF8(ve) : "?",
                  os ? UTF8(os) : "?", access(sg, F_OK) ? "no" : "yes",
                  !redir                    ? "off"
                  : ISB(ccwin, "isVisible") ? "found"
                  : ccon                    ? "aside"
                                            : "missing",
                  (int)ccr.x, (int)ccr.w,
                  !hid   ? "off"
                  : shut ? "hidden"
                  : out_ ? "out"
                         : "open");
    pthread_mutex_lock(&lgm);
    for (int i = lgn - 1; i >= 0 && i >= lgn - 80; i--) {
      int k = i % 120;
      n += snprintf(o + n, 40000 - n, "log\t%s\t%s\t%d\t%d\t%s\n", lg[k].t, lg[k].cmd, lg[k].code, lg[k].ms, lg[k].out);
    }
    pthread_mutex_unlock(&lgm);
    char *r = js(j->idn, 0, o);
    tell(j->big, r);
    free(r);
    free(o);
    free(j);
    return;
  }
  if (!strcmp(j->cmd, "home")) {
    int k = j->big - 1;
    free(j);
    if (k >= 0 && sws[k]) M0(sws[k], "close");
    show(0);
    return;
  }
  if (!strcmp(j->cmd, "fitw")) {
    int k = j->big - 1;
    free(j);
    if (k >= 0) fitw(k, atof(b + 1));
    return;
  }
  if (!strcmp(j->cmd, "ui")) {
    free(j);
    uiset(b + 1);
    return;
  }
  if (!strcmp(j->cmd, "copy")) {
    free(j);
    id pb = M0(cls("NSPasteboard"), "generalPasteboard");
    M0(pb, "clearContents");
    M2(pb, "setString:forType:", S(b + 1), S("public.utf8-plain-text"));
    return;
  }
  if (!strcmp(j->cmd, "size")) {
    free(j);
    double h = atof(b + 1);
    if (h > 0 && h < 20000) {
      want = h;
      if (ISB(win, "isVisible")) place();
    }
    return;
  }
  j->in = strdup(b + 1);
  pthread_t th;
  if (!pthread_create(&th, 0, worker, j)) pthread_detach(th);
}

static int sin_ = -1, sbig;

static void say(const char *t) {
  if (sin_ >= 0) {
    char b[64];
    int n = snprintf(b, 64, "%.40s", t);
    b[strcspn(b, "\n")] = 0;
    n = (int)strlen(b);
    b[n++] = '\n';
    if (write(sin_, b, (size_t)n) < 0) {
    }
  }
}

static void *reader(void *v) {
  long q = (long)v;
  int fd = (int)(q >> 32);
  pid_t p = (pid_t)(q & 0xffffffff);
  int big = sbig;
  FILE *f = fdopen(fd, "r");
  char b[1024];
  while (f && fgets(b, sizeof b, f)) {
    b[strcspn(b, "\n")] = 0;
    char *x = js("0", 0, b);
    char *y = malloc(strlen(x) + 32);
    sprintf(y, "hp.event(%s", strchr(x + 12, '"'));
    tell(big, y);
    free(x);
    free(y);
  }
  if (f) fclose(f);
  int st;
  while (waitpid(p, &st, 0) < 0);
  if (spid == p) {
    spid = 0;
    if (sin_ >= 0) {
      close(sin_);
      sin_ = -1;
    }
  }
  tell(big, "hp.event('closed')");
  return 0;
}

static void stream(const char *body, int big) {
  if (spid) {
    kill(spid, SIGTERM);
    spid = 0;
  }
  if (sin_ >= 0) {
    close(sin_);
    sin_ = -1;
  }
  char v[16] = {0}, x[48] = {0};
  if (sscanf(body, "%15[a-z]\n%47[A-Za-z0-9:-]", v, x) < 1) return;
  if (strcmp(v, "scan") && strcmp(v, "pair") && strcmp(v, "pairle")) return;
  char e[PATH_MAX + 8];
  snprintf(e, sizeof e, "%s/hpbt", res);
  int i[2], o[2];
  if (pipe(i) || pipe(o)) return;
  fcntl(i[1], F_SETFD, FD_CLOEXEC);
  fcntl(o[0], F_SETFD, FD_CLOEXEC);
  posix_spawn_file_actions_t f;
  posix_spawn_file_actions_init(&f);
  posix_spawn_file_actions_adddup2(&f, i[0], 0);
  posix_spawn_file_actions_adddup2(&f, o[1], 1);
  posix_spawn_file_actions_addclose(&f, i[1]);
  posix_spawn_file_actions_addclose(&f, o[0]);
  char *av[] = {e, v, x, 0};
  pid_t p;
  int r = launch(&p, av, &f);
  posix_spawn_file_actions_destroy(&f);
  close(i[0]);
  close(o[1]);
  if (r) {
    close(i[1]);
    close(o[0]);
    return;
  }
  spid = p;
  sin_ = i[1];
  sbig = big;
  pthread_t t;
  if (!pthread_create(&t, 0, reader, (void *)(((long)o[0] << 32) | (unsigned)p))) pthread_detach(t);
}

static id mitem(id menu, const char *t, const char *s, const char *k) {
  return M3(menu, "addItemWithTitle:action:keyEquivalent:", S(t), sel(s), S(k));
}

static void fail(const char *m) {
  fprintf(stderr, NAME ": %s\n", m);
  exit(1);
}

int main(int argc, char **argv) {
  signal(SIGPIPE, SIG_IGN);
  int bg = argc > 1 && !strcmp(argv[1], "--background");
  char p[PATH_MAX], r[PATH_MAX];
  uint32_t n = sizeof p;
  if (_NSGetExecutablePath(p, &n) || !realpath(p, r)) fail("path");
  char *q = strstr(r, "/Contents/MacOS/");
  if (!q) fail("run it as an app");
  *q = 0;
  snprintf(res, sizeof res, "%s/Contents/Resources", r);
  void *o = dlopen("/usr/lib/libobjc.A.dylib", RTLD_NOW);
  if (!o) fail("objc");
  const char *fw[] = {"Foundation", "AppKit", "WebKit"};
  for (int i = 0; i < 3; i++) {
    char f[128];
    snprintf(f, sizeof f, "/System/Library/Frameworks/%s.framework/%s", fw[i], fw[i]);
    if (!dlopen(f, RTLD_NOW | RTLD_GLOBAL)) fail(dlerror());
  }
  cls = dlsym(o, "objc_getClass");
  sel = dlsym(o, "sel_registerName");
  send_ = dlsym(o, "objc_msgSend");
  stret_ = dlsym(o, "objc_msgSend_stret");
  mkcls = dlsym(o, "objc_allocateClassPair");
  regcls = dlsym(o, "objc_registerClassPair");
  addm = dlsym(o, "class_addMethod");
  getproto = dlsym(o, "objc_getProtocol");
  addproto = dlsym(o, "class_addProtocol");
  poolpush = dlsym(o, "objc_autoreleasePoolPush");
  poolpop = dlsym(o, "objc_autoreleasePoolPop");
  if (!cls || !sel || !send_ || !stret_ || !mkcls || !regcls || !addm || !poolpush || !poolpop) fail("objc symbols");
  id pool = poolpush();
  id dnc = M0(cls("NSDistributedNotificationCenter"), "defaultCenter");
  // one copy only: ask a running copy to open its dropdown
  id bid = M0(M0(cls("NSBundle"), "mainBundle"), "bundleIdentifier");
  if (bid) {
    id l = M1(cls("NSRunningApplication"), "runningApplicationsWithBundleIdentifier:", bid);
    long c = ((long (*)(id, SEL))send_)(l, sel("count"));
    int me = getpid();
    for (long i = 0; i < c; i++) {
      id a = ((id(*)(id, SEL, long))send_)(l, sel("objectAtIndex:"), i);
      if (((int (*)(id, SEL))send_)(a, sel("processIdentifier")) != me) {
        if (!bg)
          ((void (*)(id, SEL, id, id, id, signed char))send_)(
              dnc, sel("postNotificationName:object:userInfo:deliverImmediately:"), S(NOTE), 0, 0, 1);
        return 0;
      }
    }
  }
  // these all drive the same card, so only one runs at a time
  {
    const char *ot[] = {"local.hp.connect11", "local.hp.wifiapp", "local.hp.wifiapp11", "local.hp.btapp",
                        "local.hp.btapp11"};
    for (int k = 0; k < 5; k++) {
      id l = M1(cls("NSRunningApplication"), "runningApplicationsWithBundleIdentifier:", S(ot[k]));
      long c = ((long (*)(id, SEL))send_)(l, sel("count"));
      for (long i = 0; i < c; i++) M0(((id(*)(id, SEL, long))send_)(l, sel("objectAtIndex:"), i), "terminate");
    }
  }
  app = M0(cls("NSApplication"), "sharedApplication");
  ML(app, "setActivationPolicy:", 1);
  id C = mkcls(cls("NSObject"), "HPCNDelegate", 0);
  addm(C, sel("eval:"), m_eval, "v@:@");
  addm(C, sel("desk:"), m_desk, "v@:@");
  addm(C, sel("applet:"), m_applet, "v@:@");
  addm(C, sel("appdraw:"), m_appdraw, "v@:@");
  addm(C, sel("hchk:"), m_hchk, "v@:@");
  addm(C, sel("hfast:"), m_hfast, "v@:@");
  addm(C, sel("dot:"), m_dot, "v@:@");
  addm(C, sel("tick:"), m_tick, "v@:@");
  addm(C, sel("drives:"), m_drives, "v@:@");
  addm(C, sel("eject:"), m_eject, "v@:@");
  addm(C, sel("ejfail:"), m_ejfail, "v@:@");
  addm(C, sel("offer:"), m_offer, "v@:@");
  addm(C, sel("reveal:"), m_reveal, "v@:@");
  addm(C, sel("cc:"), m_cc, "v@:@");
  addm(C, sel("dock:"), m_dock, "v@:@");
  addm(C, sel("accent:"), m_accent, "v@:@");
  addm(C, sel("webView:didFinishNavigation:"), m_loaded, "v@:@@");
  addm(C, sel("evalBig:"), m_evalbig, "v@:@");
  addm(C, sel("windowWillClose:"), m_closing, "v@:@");
  addm(C, sel("icon:"), m_icon, "v@:@");
  addm(C, sel("toggle:"), m_toggle, "v@:@");
  addm(C, sel("lit:"), m_lit, "v@:@");
  addm(C, sel("unlit:"), m_unlit, "v@:@");
  addm(C, sel("showNote:"), m_show, "v@:@");
  addm(C, sel("applicationShouldHandleReopen:hasVisibleWindows:"), m_reopen, "c@:@c");
  addm(C, sel("applicationShouldTerminateAfterLastWindowClosed:"), m_no, "c@:@");
  addm(C, sel("applicationDidChangeScreenParameters:"), m_screen, "v@:@");
  addm(C, sel("windowDidResignKey:"), m_hide, "v@:@");
  addm(C, sel("userContentController:didReceiveScriptMessage:"), m_msg, "v@:@@");
  const char *pn[] = {"WKScriptMessageHandler", "NSApplicationDelegate", "NSWindowDelegate", "WKNavigationDelegate"};
  for (int i = 0; i < 4; i++) {
    id pr = getproto(pn[i]);
    if (pr) addproto(C, pr);
  }
  regcls(C);
  del_ = M0(M0(C, "alloc"), "init");
  M1(app, "setDelegate:", del_);
  ((void (*)(id, SEL, id, SEL, id, id))send_)(dnc, sel("addObserver:selector:name:object:"), del_, sel("showNote:"),
                                              S(NOTE), 0);
  ((void (*)(id, SEL, id, SEL, id, id))send_)(M0(cls("NSNotificationCenter"), "defaultCenter"),
                                              sel("addObserver:selector:name:object:"), del_, sel("accent:"),
                                              S("NSSystemColorsDidChangeNotification"), 0);
// hidden menus, needed for copy and paste in the password box
#define MENU(t) M1(M0(cls("NSMenu"), "alloc"), "initWithTitle:", S(t))
  id bar = MENU(""), mA = MENU(NAME), mE = MENU("Edit"), iA = M0(M0(cls("NSMenuItem"), "alloc"), "init"),
     iE = M0(M0(cls("NSMenuItem"), "alloc"), "init");
  mitem(mA, "Close Window", "performClose:", "w");
  mitem(mA, "Minimise", "performMiniaturize:", "m");
  mitem(mA, "Quit " NAME, "terminate:", "q");
  mitem(mE, "Undo", "undo:", "z");
  mitem(mE, "Cut", "cut:", "x");
  mitem(mE, "Copy", "copy:", "c");
  mitem(mE, "Paste", "paste:", "v");
  mitem(mE, "Select All", "selectAll:", "a");
  M1(iA, "setSubmenu:", mA);
  M1(iE, "setSubmenu:", mE);
  M1(bar, "addItem:", iA);
  M1(bar, "addItem:", iE);
  M1(app, "setMainMenu:", bar);
  // dropdown panel: borderless, takes typing without stealing the front app
  dragK = mkcls(cls("NSView"), "HPCNDrag", 0);
  addm(dragK, sel("mouseDown:"), m_down, "v@:@");
  addm(dragK, sel("acceptsFirstMouse:"), m_first, "c@:@");
  regcls(dragK);
  id P = mkcls(cls("NSPanel"), "HPCNPanel", 0);
  addm(P, sel("canBecomeKeyWindow"), m_yes, "c@:");
  regcls(P);
  Rect R = {0, 0, WIDTH, want};
  win = ((id(*)(id, SEL, Rect, unsigned long, unsigned long, signed char))send_)(
      M0(P, "alloc"), sel("initWithContentRect:styleMask:backing:defer:"), R, 128, 2, 0);
  M1(win, "setTitle:", S(NAME));
  MB(win, "setOpaque:", 0);
  M1(win, "setBackgroundColor:", M0(cls("NSColor"), "clearColor"));
  MB(win, "setHasShadow:", 1);
  MB(win, "setReleasedWhenClosed:", 0);
  MB(win, "setHidesOnDeactivate:", 0);
  ML(win, "setLevel:", 101);
  ML(win, "setCollectionBehavior:", 1 | 8 | 256);
  ML(win, "setAnimationBehavior:", 2);
  M1(win, "setDelegate:", del_);
  fx = ((id(*)(id, SEL, Rect))send_)(M0(cls("NSVisualEffectView"), "alloc"), sel("initWithFrame:"), R);
  ML(fx, "setMaterial:", 5);
  ML(fx, "setBlendingMode:", 0);
  ML(fx, "setState:", 1);
  ML(fx, "setAutoresizingMask:", 18);
  corners();
  M1(win, "setContentView:", fx);
  cfg = M0(M0(cls("WKWebViewConfiguration"), "alloc"), "init");
  M2(M0(cfg, "userContentController"), "addScriptMessageHandler:name:", del_, S("hp"));
  web = webview(R);
  M1(fx, "addSubview:", web);
  id html = page("ui.html", 0);
  if (!html) fail("ui.html");
  item =
      M0(((id(*)(id, SEL, double))send_)(M0(cls("NSStatusBar"), "systemStatusBar"), sel("statusItemWithLength:"), -1.0),
         "retain");
  if (pref("HPCNmain", -1) < 0) pref("HPCNmain", 0);
  M1(item, "setAutosaveName:", S("HPCNmain"));
  id btn = M0(item, "button"),
     im = M2(cls("NSImage"), "imageWithSystemSymbolName:accessibilityDescription:", S("wifi"), S(NAME));
  if (im)
    M1(btn, "setImage:", im);
  else
    M1(btn, "setTitle:", S("WiFi"));
  M1(btn, "setTarget:", del_);
  M1(btn, "setAction:", sel("toggle:"));
  M2(web, "loadHTMLString:baseURL:", html, 0);
  {
    id T = mkcls(cls("NSView"), "HPCNTap", 0);
    addm(T, sel("mouseDown:"), m_ccdown, "v@:@");
    addm(T, sel("rightMouseDown:"), m_ccright, "v@:@");
    addm(T, sel("acceptsFirstMouse:"), m_first, "c@:@");
    regcls(T);
    Rect q = {0, 0, 30, 24};
    ccwin = ((id(*)(id, SEL, Rect, unsigned long, unsigned long, signed char))send_)(
        M0(cls("NSPanel"), "alloc"), sel("initWithContentRect:styleMask:backing:defer:"), q, 128, 2, 0);
    MB(ccwin, "setOpaque:", 0);
    MB(ccwin, "setHasShadow:", 0);
    MB(ccwin, "setReleasedWhenClosed:", 0);
    MB(ccwin, "setHidesOnDeactivate:", 0);
    ML(ccwin, "setLevel:", 27);
    ML(ccwin, "setCollectionBehavior:", 1 | 16 | 256);
    M1(ccwin, "setBackgroundColor:",
       ((id(*)(id, SEL, double, double))send_)(cls("NSColor"), sel("colorWithWhite:alpha:"), 1, .01));
    MB(ccwin, "setIgnoresMouseEvents:", 0);
    id v = ((id(*)(id, SEL, Rect))send_)(M0(T, "alloc"), sel("initWithFrame:"), q);
    M1(v, "setToolTip:", S("Top Right Corner Corrector (right-click, then click, for Apple's Control Centre)"));
    M1(ccwin, "setContentView:", v);
  }
  uiload();
  uiapply();
  m_cc(0, 0, 0);
  appset();
  trayset();
  deskset();
  m_tick(0, 0, 0);
  {
    pthread_t q;
    if (!pthread_create(&q, 0, appwatch, 0)) pthread_detach(q);
  }
  {
    id nc = M0(M0(cls("NSWorkspace"), "sharedWorkspace"), "notificationCenter");
    const char *nn[] = {"NSWorkspaceDidMountNotification", "NSWorkspaceDidUnmountNotification",
                        "NSWorkspaceDidRenameVolumeNotification"};
    for (int i = 0; i < 3; i++)
      ((void (*)(id, SEL, id, SEL, id, id))send_)(nc, sel("addObserver:selector:name:object:"), del_, sel("drives:"),
                                                  S(nn[i]), 0);
  }
  {
    pthread_t q;
    if (!pthread_create(&q, 0, eqkeep, 0)) pthread_detach(q);
  }
  claim = !bg;
  pthread_t th;
  if (!pthread_create(&th, 0, watcher, 0)) pthread_detach(th);
  if (!bg)
    ((void (*)(id, SEL, SEL, id, double))send_)(del_, sel("performSelector:withObject:afterDelay:"), sel("showNote:"),
                                                0, 0.6);
  poolpop(pool);
  M0(app, "run");
  return 0;
}
