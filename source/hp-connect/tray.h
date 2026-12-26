// Hidden icons: a solid circle in the menu bar that turns into a left arrow while the icons are out, and just left of
// it an invisible spacer. Making the spacer very wide pushes everything to its left off the screen. Quit or crash and
// the spacer is gone, so the icons always come back.
typedef struct {
  double x, y;
} Pt;

static id dot, sep, ej, tdr, ap_[4];
static int shut, out_, cmdk;
static double peek;

static double pref(const char *n, double set) {
  char k[80];
  snprintf(k, 80, "NSStatusItem Preferred Position %s", n);
  id d = M0(cls("NSUserDefaults"), "standardUserDefaults");
  if (set >= 0) {
    ((void (*)(id, SEL, double, id))send_)(d, sel("setDouble:forKey:"), set, S(k));
    return set;
  }
  id v = M1(d, "objectForKey:", S(k));
  return v ? ((double (*)(id, SEL))send_)(v, sel("doubleValue")) : -1;
}

static id mkitem(const char *name, double len) {
  id i =
      M0(((id(*)(id, SEL, double))send_)(M0(cls("NSStatusBar"), "systemStatusBar"), sel("statusItemWithLength:"), len),
         "retain");
  M1(i, "setAutosaveName:", S(name));
  MB(i, "setVisible:", 1);
  return i;
}

static void seplen(double n) {
  if (sep) ((void (*)(id, SEL, double))send_)(sep, sel("setLength:"), n);
  shut = n > 2;
}

static int frameof(id it, Rect *r) {
  id w = it ? M0(M0(it, "button"), "window") : 0;
  if (!w) return 0;
  *r = RECT(w, "frame");
  return r->w > 0;
}

// The spacer only exists while icons are hidden. macOS pads even an empty item, so leaving it there would show as a gap
// beside the arrow.
static double sepborn, septry;
static int sepalt;

static void rmsep(void) {
  if (sep) {
    M1(M0(cls("NSStatusBar"), "systemStatusBar"), "removeStatusItem:", sep);
    M0(sep, "release");
    sep = 0;
  }
  shut = 0;
}

static void mksep(void) {
  double p = pref("HPCNdot", -1);
  if (p < 0) p = 10;
  Rect b;
  id s0 = M0(M0(cls("NSScreen"), "screens"), "firstObject");
  if (sepalt && s0 && frameof(dot, &b)) {
    Rect f = RECT(s0, "frame");
    p = f.x + f.w - b.x;
  }
  rmsep();
  pref("HPCNsep", p + 1);
  sep = mkitem("HPCNsep", 1);
  id k = M0(sep, "button");
  MB(k, "setEnabled:", 0);
  sepborn = now();
}

static id sym(const char *n, double pt, double wt) {
  id c = cls("NSImageSymbolConfiguration"),
     im = M2(cls("NSImage"), "imageWithSystemSymbolName:accessibilityDescription:", S(n), S("Hidden icons"));
  if (im && c)
    im = M1(im, "imageWithSymbolConfiguration:",
            ((id(*)(id, SEL, double, double))send_)(c, sel("configurationWithPointSize:weight:"), pt, wt));
  if (im) MB(im, "setTemplate:", 1);
  return im;
}

// Apple's Control Centre icon fills pixel rows 5 to 18 of the menu bar, so its middle is 12 points from the top. Every
// icon here is trimmed to its visible shape, scaled to a set height and drawn around that same middle.
#define CAN 22.0
#define MID 12.0
static double base = 1;
static int based;

static struct {
  int key;
  id im;
} fc[40];

static int fcn;

static double canvasy(double ink, double top) {
  double y = CAN - (MID - ink / 2 - top) - ink;
  if (y < 0) y = 0;
  if (y > CAN - ink) y = CAN - ink;
  return y;
}

static int inkbox(id src, Rect *o) {
  id td = M0(src, "TIFFRepresentation"), rp = td ? M1(cls("NSBitmapImageRep"), "imageRepWithData:", td) : 0;
  if (!rp) return 0;
  long w = ((long (*)(id, SEL))send_)(rp, sel("pixelsWide")), h = ((long (*)(id, SEL))send_)(rp, sel("pixelsHigh"));
  if (w < 1 || h < 1 || w > 400 || h > 400) return 0;
  long x0 = w, x1 = -1, y0 = h, y1 = -1;
  for (long y = 0; y < h; y++)
    for (long x = 0; x < w; x++) {
      id c = ((id(*)(id, SEL, long, long))send_)(rp, sel("colorAtX:y:"), x, y);
      if (c && ((double (*)(id, SEL))send_)(c, sel("alphaComponent")) > .12) {
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
      }
    }
  if (x1 < x0) return 0;
  Size z = ((Size(*)(id, SEL))send_)(src, sel("size"));
  double fx = z.w / w, fy = z.h / h;
  *o = (Rect){x0 * fx, (h - 1 - y1) * fy, (x1 - x0 + 1) * fx, (y1 - y0 + 1) * fy};
  return 1;
}

static id fitim(int key, id src, double ink) {
  for (int i = 0; i < fcn; i++)
    if (fc[i].key == key) return fc[i].im;
  if (!src) return 0;
  id pool = poolpush();
  id C = cls("NSImageSymbolConfiguration"),
     big = C ? M1(src, "imageWithSymbolConfiguration:",
                  ((id(*)(id, SEL, double, double))send_)(C, sel("configurationWithPointSize:weight:"), 48,
                                                          key == 1 ? .4 : .23))
             : 0;
  if (!big) big = src;
  Rect b;
  id o = 0;
  if (inkbox(big, &b) && b.h > 0) {
    double w = (double)(long)(b.w * ink / b.h + .5);
    if (w < 4) w = 4;
    if (w > 26) w = 26;
    Size z = {w, CAN};
    o = ((id(*)(id, SEL, Size))send_)(M0(cls("NSImage"), "alloc"), sel("initWithSize:"), z);
    M0(o, "lockFocus");
    id g = M0(cls("NSGraphicsContext"), "currentContext");
    if (g) ML(g, "setImageInterpolation:", 3);
    Rect to = {0, canvasy(ink, base), w, ink};
    ((void (*)(id, SEL, Rect, Rect, unsigned long, double))send_)(big, sel("drawInRect:fromRect:operation:fraction:"),
                                                                  to, b, 2, 1.0);
    M0(o, "unlockFocus");
    MB(o, "setTemplate:", 1);
    if (fcn < 40) {
      fc[fcn].key = key;
      fc[fcn++].im = o;
    }
  }
  poolpop(pool);
  return o ? o : src;
}

static id ballim(void) {
  for (int i = 0; i < fcn; i++)
    if (fc[i].key == 0) return fc[i].im;
  Size z = {10, CAN};
  id o = ((id(*)(id, SEL, Size))send_)(M0(cls("NSImage"), "alloc"), sel("initWithSize:"), z);
  M0(o, "lockFocus");
  M0(M0(cls("NSColor"), "blackColor"), "set");
  Rect r = {0, canvasy(10, base), 10, 10};
  M0(((id(*)(id, SEL, Rect))send_)(cls("NSBezierPath"), sel("bezierPathWithOvalInRect:"), r), "fill");
  M0(o, "unlockFocus");
  MB(o, "setTemplate:", 1);
  if (fcn < 40) {
    fc[fcn].key = 0;
    fc[fcn++].im = o;
  }
  return o;
}

static void face(void) {
  if (!dot) return;
  id im = out_ ? fitim(1, sym("chevron.left", 12, .4), 10) : ballim(), b = M0(dot, "button");
  if (im)
    M1(b, "setImage:", im);
  else
    M1(b, "setTitle:", S(out_ ? "\xE2\x80\xB9" : "\xE2\x97\x8F"));
  M1(b, "setToolTip:", S(out_ ? "Hide icons" : "Show hidden icons"));
}

static void appdraw(void);
static void mainim(void);
static void ejim(void);

// ask macOS where it really puts a picture inside the menu bar, then redraw once with that
static void measure(void) {
  if (based >= 20) return;
  id it = dot ? dot : item;
  id b = it ? M0(it, "button") : 0, w = b ? M0(b, "window") : 0, ce = b ? M0(b, "cell") : 0,
     im = b ? M0(b, "image") : 0;
  if (!w || !ce || !im || ((Size(*)(id, SEL))send_)(im, sel("size")).h != CAN) return;
  based++;
  id sc = M0(M0(cls("NSScreen"), "screens"), "firstObject");
  Rect f = RECT(sc, "frame"), wf = RECT(w, "frame"), bd = RECT(b, "bounds");
  Rect ir = ((Rect(*)(id, SEL, Rect))stret_)(ce, sel("imageRectForBounds:"), bd),
       wr = ((Rect(*)(id, SEL, Rect, id))stret_)(b, sel("convertRect:toView:"), ir, 0);
  double top = f.y + f.h - (wf.y + wr.y + wr.h);
  if (ir.h < CAN - .6 || ir.h > CAN + .6 || top < -1 || top > 5) return;
  based = 20;
  char m[80];
  snprintf(m, 80, "menu bar picture starts %.2f from the top, bar item %.0f high", top, wf.h);
  note("align", 0, 0, m);
  top = (double)(long)(top + 1.5) - 1;
  if (top != base) {
    base = top;
    for (int i = 0; i < fcn; i++) M0(fc[i].im, "release");
    fcn = 0;
    face();
    mainim();
    ejim();
    appdraw();
  }
}

// every menu bar icon of other apps, from the same permission-free window list
struct mi {
  int id_, pid;
  double x, y, w, h;
};

static id (*wlist)(unsigned, unsigned);

static int icons(struct mi *o, int max, int all) {
  if (!wlist) {
    void *cg = dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics", RTLD_NOW);
    if (cg) wlist = dlsym(cg, "CGWindowListCopyWindowInfo");
    if (!wlist) return 0;
  }
  id l = wlist(all ? 0 : 1, 0);
  long c = l ? ((long (*)(id, SEL))send_)(l, sel("count")) : 0;
  int n = 0, me = getpid();
  for (long i = 0; i < c && n < max; i++) {
    id d = ((id(*)(id, SEL, long))send_)(l, sel("objectAtIndex:"), i);
    int pid = (int)num(d, "kCGWindowOwnerPID");
    if (pid == me || (int)num(d, "kCGWindowLayer") != 25 || num(d, "kCGWindowAlpha") <= 0) continue;
    id b = M1(d, "objectForKey:", S("kCGWindowBounds"));
    if (!b) continue;
    struct mi m = {(int)num(d, "kCGWindowNumber"), pid, num(b, "X"), num(b, "Y"), num(b, "Width"), num(b, "Height")};
    if (m.y < -1 || m.y > 4 || m.h < 15 || m.h > 60 || m.w < 8 || m.w > 500) continue;
    o[n++] = m;
  }
  if (l) M0(l, "release");
  return n;
}

// what to do this tick: 1 bring the icons out, 2 hide them, 0 nothing
static int traytick(int cmd, int btn, int up, double t) {
  if (cmd && (up || (cmdk && btn))) {
    cmdk = 1;
    peek = t + .1;
    return shut;
  }
  if (cmdk && btn) {
    peek = t + .1;
    return 0;
  }
  cmdk = 0;
  return !shut && !out_ && t > peek ? 2 : 0;
}

// No waiting: once a spot has worked, the spacer goes back in at full width in one go and is checked just after. A new
// spot is checked first, every 30 ms.
static double okp = -1;
static int okalt, fasts;

static void later(const char *s, double d) {
  ((void (*)(id, SEL, SEL, id, double))send_)(del_, sel("performSelector:withObject:afterDelay:"), sel(s), 0, d);
}

static int between(Rect a, Rect b) {
  double e = a.x + a.w > b.x ? a.x : a.x + a.w - 1;
  if (a.x > b.x) return 1;
  struct mi m[64];
  int n = icons(m, 64, 0);
  for (int i = 0; i < n; i++)
    if (m[i].x >= e && m[i].x + m[i].w <= b.x + 1) return 1;
  return 0;
}

static void collapse(void) {
  if (!hid || !dot || shut) return;
  if (!sep) {
    if (okp >= 0 && pref("HPCNdot", -1) == okp) {
      sepalt = okalt;
      mksep();
      seplen(10000);
      later("hchk:", .08);
    } else {
      sepalt = 0;
      mksep();
      fasts = 0;
      later("hfast:", .03);
    }
    return;
  }
  Rect a, b;
  if (!frameof(sep, &a) || !frameof(dot, &b))
    return; // never hide anything unless the spacer really is left of the circle
  int gap = a.x > b.x;
  struct mi m[64];
  int n = icons(m, 64, 0);
  for (int i = 0; i < n && !gap; i++)
    if (m[i].x >= a.x && m[i].x + m[i].w <= b.x + 1) gap = 1;
  Rect e;
  if (frameof(ej, &e) && e.x >= a.x && e.x < b.x) gap = 1;
  for (int i = 0; i < 4; i++)
    if (frameof(ap_[i], &e) && e.x >= a.x && e.x < b.x) gap = 1;
  if (gap) {
    if (now() - sepborn < .6) return;
    if (now() - septry < 2) return;
    septry = now();
    sepalt = !sepalt;
    mksep();
    return;
  }
  okp = pref("HPCNdot", -1);
  okalt = sepalt;
  seplen(10000);
}

// drives that can be unplugged. The disk service says how each one is connected; built-in disks are left out, also when
// a Hackintosh calls them external.
static id drives(void) {
  static void *da, *ses;
  static void *(*mk)(void *, void *, void *);
  static id (*de)(void *);
  static void *(*sc)(void *);
  id out = M0(cls("NSMutableArray"), "array");
  if (!da) {
    da = dlopen("/System/Library/Frameworks/DiskArbitration.framework/DiskArbitration", RTLD_NOW);
    if (da) {
      mk = dlsym(da, "DADiskCreateFromVolumePath");
      de = dlsym(da, "DADiskCopyDescription");
      sc = dlsym(da, "DASessionCreate");
      if (sc) ses = sc(0);
    }
  }
  if (!mk || !de || !ses) return out;
  id l =
      ((id(*)(id, SEL, id, unsigned long))send_)(M0(cls("NSFileManager"), "defaultManager"),
                                                 sel("mountedVolumeURLsIncludingResourceValuesForKeys:options:"), 0, 2);
  long n = l ? ((long (*)(id, SEL))send_)(l, sel("count")) : 0;
  for (long i = 0; i < n; i++) {
    id u = ((id(*)(id, SEL, long))send_)(l, sel("objectAtIndex:"), i);
    const char *p = UTF8(M0(u, "path"));
    if (!p || strncmp(p, "/Volumes/", 9)) continue;
    void *d = mk(0, ses, u);
    if (!d) continue;
    id q = de(d);
    M0(d, "release");
    if (!q) continue;
    id pr = M1(q, "objectForKey:", S("DADeviceProtocol"));
    const char *pc = pr ? UTF8(pr) : "";
    int usb = !strcmp(pc, "USB"),
        in = !strncmp(pc, "SATA", 4) || !strncmp(pc, "PCI", 3) || !strncmp(pc, "ATA", 3) || !strncmp(pc, "NVM", 3),
        rem = num(q, "DAMediaEjectable") > 0 || num(q, "DAMediaRemovable") > 0;
    if (usb || (rem && !in)) {
      id nm = M1(q, "objectForKey:", S("DAVolumeName")), rec = M0(cls("NSMutableDictionary"), "dictionary");
      M2(rec, "setObject:forKey:", u, S("u"));
      M2(rec, "setObject:forKey:", nm ? nm : M0(u, "lastPathComponent"), S("n"));
      M2(rec, "setObject:forKey:",
         S(usb                                                        ? "USB drive"
           : !strncmp(pc, "Secure", 6)                                ? "Memory card"
           : !strncmp(pc, "Virtual", 7) || !strncmp(pc, "Disk Im", 7) ? "Disk image"
                                                                      : "External drive"),
         S("k"));
      M1(out, "addObject:", rec);
    }
    M0(q, "release");
  }
  return out;
}

static void m_hchk(id s, SEL c, id x) {
  (void)s;
  (void)c;
  (void)x;
  Rect a, b;
  if (!shut || !sep || !frameof(sep, &a) || !frameof(dot, &b)) return;
  if (between(a, b)) {
    okp = -1;
    rmsep();
    collapse();
  }
}

static void m_hfast(id s, SEL c, id x) {
  (void)s;
  (void)c;
  (void)x;
  if (out_ || shut || !sep || fasts++ > 40) return;
  collapse();
  if (!shut) later("hfast:", .03);
}

static void ejim(void) {
  if (!ej) return;
  id im = fitim(2, sym("eject.fill", 13, 0), 10), b = M0(ej, "button");
  if (im)
    M1(b, "setImage:", im);
  else
    M1(b, "setTitle:", S("\xE2\x8F\x8F"));
}

static void m_drives(id s, SEL c, id a) {
  (void)s;
  (void)c;
  (void)a;
  if (tdr) {
    M0(tdr, "release");
    tdr = 0;
  }
  if (!hid || !dot) return;
  tdr = M0(drives(), "retain");
  long n = ((long (*)(id, SEL))send_)(tdr, sel("count"));
  if (!n) {
    if (ej) MB(ej, "setVisible:", 0);
    return;
  }
  if (!ej) {
    double p = pref("HPCNdot", -1);
    if (pref("HPCNej", -1) < 0) pref("HPCNej", (p < 0 ? 10 : p) + 3);
    ej = mkitem("HPCNej", -1.0);
    id b = M0(ej, "button");
    ejim();
    M1(b, "setToolTip:", S("Remove USB and external drives"));
  }
  id m = M0(M0(cls("NSMenu"), "alloc"), "init");
  for (long i = 0; i < n; i++) {
    id r = ((id(*)(id, SEL, long))send_)(tdr, sel("objectAtIndex:"), i);
    char b[300];
    snprintf(b, 300, "Eject %.180s (%s)", UTF8(M1(r, "objectForKey:", S("n"))), UTF8(M1(r, "objectForKey:", S("k"))));
    id t = S(b), k = M3(m, "addItemWithTitle:action:keyEquivalent:", t ? t : S("Eject drive"), sel("eject:"), S(""));
    M1(k, "setTarget:", del_);
    M1(k, "setRepresentedObject:", r);
  }
  if (n > 1) {
    M1(m, "addItem:", M0(cls("NSMenuItem"), "separatorItem"));
    id k = M3(m, "addItemWithTitle:action:keyEquivalent:", S("Eject All"), sel("eject:"), S(""));
    M1(k, "setTarget:", del_);
  }
  M1(ej, "setMenu:", m);
  M0(m, "release");
  MB(ej, "setVisible:", 1);
}

// safe removal, the same call Finder's eject button uses. It can take a while, so it runs on its own thread.
static void *ejector(void *v) {
  id l = v, pool = poolpush();
  long n = ((long (*)(id, SEL))send_)(l, sel("count"));
  for (long i = 0; i < n; i++) {
    id r = ((id(*)(id, SEL, long))send_)(l, sel("objectAtIndex:"), i), e = 0;
    if (access(UTF8(M0(M1(r, "objectForKey:", S("u")), "path")), F_OK)) continue;
    int ok = ((signed char (*)(id, SEL, id, id *))send_)(M0(cls("NSWorkspace"), "sharedWorkspace"),
                                                         sel("unmountAndEjectDeviceAtURL:error:"),
                                                         M1(r, "objectForKey:", S("u")), &e);
    id d = e ? M0(e, "localizedDescription") : 0;
    const char *t = d ? UTF8(d) : "Something is still using it.";
    note("eject", !ok, 0, ok ? "ejected" : t);
    char b[600];
    snprintf(b, 600, "%.150s\n%.400s", UTF8(M1(r, "objectForKey:", S("n"))), t);
    if (!ok) onmain("ejfail:", b);
  }
  M0(l, "release");
  poolpop(pool);
  onmain("drives:", "");
  return 0;
}

static void m_eject(id s, SEL c, id k) {
  (void)s;
  (void)c;
  id r = M0(k, "representedObject"), l = r ? M1(cls("NSArray"), "arrayWithObject:", r) : tdr;
  if (!l) return;
  M0(l, "retain");
  pthread_t t;
  if (!pthread_create(&t, 0, ejector, l))
    pthread_detach(t);
  else
    M0(l, "release");
}

static void m_ejfail(id s, SEL c, id t) {
  (void)s;
  (void)c;
  char b[600];
  snprintf(b, 600, "%s", UTF8(t));
  char *d = strchr(b, '\n');
  if (!d) return;
  *d++ = 0;
  char h[220];
  snprintf(h, 220, "Don\xE2\x80\x99t unplug %s yet", b);
  id a = M0(M0(cls("NSAlert"), "alloc"), "init");
  M1(a, "setMessageText:", S(h));
  M1(a, "setInformativeText:", S(d));
  ML(app, "activateIgnoringOtherApps:", 1);
  M0(a, "runModal");
  M0(a, "release");
}

static void m_dot(id s, SEL c, id x) {
  (void)s;
  (void)c;
  (void)x;
  out_ = !out_;
  face();
  if (out_)
    rmsep();
  else
    collapse();
  note("tray", 0, 0, out_ ? "icons out" : shut ? "icons hidden" : "hiding");
}

// five times a second: holding Command at the menu bar brings the icons out so they can be dragged in or out; let go
// and they hide again
static void deskset(void);
static id deskw;

static void m_tick(id s, SEL c, id a) {
  (void)s;
  (void)c;
  (void)a;
  {
    static int n;
    if (++n % 15 == 0 && deskw && desk) {
      id p = M0(M0(dot ? dot : item, "button"), "effectiveAppearance");
      if (p) M1(deskw, "setAppearance:", p);
    }
  }
  measure();
  if (hid && dot) {
    id E = cls("NSEvent");
    int cmd = (((unsigned long (*)(id, SEL))send_)(E, sel("modifierFlags")) >> 20) & 1,
        btn = ((unsigned long (*)(id, SEL))send_)(E, sel("pressedMouseButtons")) & 1;
    Pt p = ((Pt(*)(id, SEL))send_)(E, sel("mouseLocation"));
    id sc = M0(M0(cls("NSScreen"), "screens"), "firstObject");
    Rect f = sc ? RECT(sc, "frame") : (Rect){0, 0, 0, 0};
    int go = traytick(cmd, btn, p.y > f.y + f.h - 30, now());
    if (go == 1) rmsep();
    if (go == 2) collapse();
  }
  ((void (*)(id, SEL, SEL, id, double))send_)(del_, sel("performSelector:withObject:afterDelay:"), sel("tick:"), 0, .2);
}

static void trayset(void) {
  id sb = M0(cls("NSStatusBar"), "systemStatusBar");
  if (hid && !dot) {
    if (pref("HPCNdot", -1) < 0) pref("HPCNdot", 10);
    dot = mkitem("HPCNdot", -1.0);
    id b = M0(dot, "button");
    M1(b, "setTarget:", del_);
    M1(b, "setAction:", sel("dot:"));
    out_ = 0;
    face();
    peek = now() + 2;
    m_drives(0, 0, 0);
  } else if (!hid && dot) {
    id *k[] = {&sep, &ej, &dot};
    for (int i = 0; i < 3; i++)
      if (*k[i]) {
        M1(sb, "removeStatusItem:", *k[i]);
        M0(*k[i], "release");
        *k[i] = 0;
      }
    shut = out_ = 0;
  }
}

// Show Desktop: a slim strip in the empty gap right of the clock, where Windows has it. Click once to show the desktop,
// again to bring everything back.
static id deskv;

static void m_desk(id s, SEL c, id e) {
  (void)s;
  (void)c;
  (void)e;
  hide();
  static void (*go)(id, int);
  if (!go) {
    void *as = dlopen("/System/Library/Frameworks/ApplicationServices.framework/ApplicationServices", RTLD_NOW);
    if (as) go = dlsym(as, "CoreDockSendNotification");
  }
  if (go)
    go(S("com.apple.showdesktop.awake"), 0);
  else {
    char *av[] = {"/System/Applications/Mission Control.app/Contents/MacOS/Mission Control", "1", 0};
    pid_t p;
    if (!launch(&p, av, 0)) waitpid(p, 0, 0);
  }
  note("desktop", 0, 0, go ? "dock call" : "Mission Control");
}

static void m_dkin(id s, SEL c, id e) {
  (void)s;
  (void)c;
  (void)e;
  ((void (*)(id, SEL, double))send_)(deskv, sel("setAlphaValue:"), 1.0);
}

static void m_dkout(id s, SEL c, id e) {
  (void)s;
  (void)c;
  (void)e;
  ((void (*)(id, SEL, double))send_)(deskv, sel("setAlphaValue:"), .55);
}

static void deskset(void) {
  id sc = M0(M0(cls("NSScreen"), "screens"), "firstObject");
  if (!sc) return;
  if (!desk) {
    if (deskw) M1(deskw, "orderOut:", 0);
    return;
  }
  Rect f = RECT(sc, "frame"), v = RECT(sc, "visibleFrame");
  double h = f.y + f.h - v.y - v.h;
  if (h < 20 || h > 50) h = 24;
  Rect r = {f.x + f.w - 12, f.y + f.h - h, 12, h};
  if (!deskw) {
    id K = mkcls(cls("NSView"), "HPCNDesk", 0);
    addm(K, sel("mouseDown:"), m_desk, "v@:@");
    addm(K, sel("mouseEntered:"), m_dkin, "v@:@");
    addm(K, sel("mouseExited:"), m_dkout, "v@:@");
    addm(K, sel("acceptsFirstMouse:"), m_first, "c@:@");
    regcls(K);
    Rect z = {0, 0, 12, h};
    deskw = ((id(*)(id, SEL, Rect, unsigned long, unsigned long, signed char))send_)(
        M0(cls("NSPanel"), "alloc"), sel("initWithContentRect:styleMask:backing:defer:"), z, 128, 2, 0);
    MB(deskw, "setOpaque:", 0);
    MB(deskw, "setHasShadow:", 0);
    MB(deskw, "setReleasedWhenClosed:", 0);
    MB(deskw, "setHidesOnDeactivate:", 0);
    ML(deskw, "setLevel:", 27);
    ML(deskw, "setCollectionBehavior:", 1 | 16);
    M1(deskw, "setBackgroundColor:",
       ((id(*)(id, SEL, double, double))send_)(cls("NSColor"), sel("colorWithWhite:alpha:"), 1, .01));
    MB(deskw, "setIgnoresMouseEvents:", 0);
    id k = ((id(*)(id, SEL, Rect))send_)(M0(K, "alloc"), sel("initWithFrame:"), z);
    M1(k, "setToolTip:", S("Show Desktop"));
    ML(k, "setAutoresizingMask:", 18);
    Size is = {3, 14};
    id im = ((id(*)(id, SEL, Size))send_)(M0(cls("NSImage"), "alloc"), sel("initWithSize:"), is);
    M0(im, "lockFocus");
    M0(M0(cls("NSColor"), "blackColor"), "set");
    Rect pr = {0, 0, 3, 14};
    M0(((id(*)(id, SEL, Rect, double, double))send_)(cls("NSBezierPath"),
                                                     sel("bezierPathWithRoundedRect:xRadius:yRadius:"), pr, 1.5, 1.5),
       "fill");
    M0(im, "unlockFocus");
    MB(im, "setTemplate:", 1);
    Rect q = {8, h - MID - 7, 3, 14};
    id IV = mkcls(cls("NSImageView"), "HPCNPill", 0);
    addm(IV, sel("mouseDown:"), m_desk, "v@:@");
    addm(IV, sel("acceptsFirstMouse:"), m_first, "c@:@");
    regcls(IV);
    deskv = ((id(*)(id, SEL, Rect))send_)(M0(IV, "alloc"), sel("initWithFrame:"), q);
    M1(deskv, "setImage:", im);
    M1(deskv, "setContentTintColor:", M0(cls("NSColor"), "labelColor"));
    ((void (*)(id, SEL, double))send_)(deskv, sel("setAlphaValue:"), .55);
    M1(k, "addSubview:", deskv);
    id ta = ((id(*)(id, SEL, Rect, unsigned long, id, id))send_)(
        M0(cls("NSTrackingArea"), "alloc"), sel("initWithRect:options:owner:userInfo:"), z, 1 | 128 | 512, k, 0);
    M1(k, "addTrackingArea:", ta);
    M1(deskw, "setContentView:", k);
  }
  id ap = M0(M0(dot ? dot : item, "button"), "effectiveAppearance");
  if (ap) M1(deskw, "setAppearance:", ap);
  ((void (*)(id, SEL, Rect, signed char))send_)(deskw, sel("setFrame:display:"), r, 1);
  {
    Rect q = {8, h - MID - 7, 3, 14};
    ((void (*)(id, SEL, Rect))send_)(deskv, sel("setFrame:"), q);
  }
  M0(deskw, "orderFrontRegardless");
}

// one menu bar icon each for Wi-Fi, Bluetooth, the equaliser and mute. Click opens its window (mute just mutes);
// right-click turns it on or off (mute opens Sound).
static int st_bt, st_eq, st_mute;

static void mainim(void) {
  id im = wifiim ? fitim(100 + wifikey, wifiim, 12) : 0;
  if (im) M1(M0(item, "button"), "setImage:", im);
}

static const char *const apn[] = {"Wi-Fi", "Bluetooth", "Equaliser", "Mute"};

static void appdraw(void) {
  for (int i = 0; i < 4; i++)
    if (ap_[i]) {
      id b = M0(ap_[i], "button"), im = 0;
      int on = 1;
      if (i == 0) {
        im = fitim(100 + wifikey, wifiim ? wifiim : sym("wifi", 14, .23), 12);
        on = wifion;
      } else if (i == 1) {
        on = st_bt;
        id I = cls("NSImage");
        const char *pv = "imageWithPrivateSystemSymbolName:accessibilityDescription:";
        if (((signed char (*)(id, SEL, SEL))send_)(I, sel("respondsToSelector:"), sel(pv)))
          im = M2(I, pv, S("bluetooth"), S("Bluetooth"));
        if (im)
          im = fitim(3, im, 14);
        else
          im = fitim(4, sym("dot.radiowaves.left.and.right", 13, .23), 12);
      } else if (i == 2) {
        im = fitim(5, sym("slider.vertical.3", 13, .23), 12);
        on = st_eq;
      } else
        im = st_mute ? fitim(6, sym("speaker.slash.fill", 13, .23), 14)
                     : fitim(7, sym("speaker.wave.2.fill", 13, .23), 12);
      if (im)
        M1(b, "setImage:", im);
      else
        M1(b, "setTitle:", S(apn[i]));
      MB(b, "setAppearsDisabled:", !on);
      char t[120];
      snprintf(t, 120, i == 3 ? "%s. Click to %s, right-click for Sound" : "%s is %s. Right-click turns it %s",
               i == 3 ? (st_mute ? "Muted" : "Sound is on") : apn[i],
               i == 3 ? (st_mute ? "unmute" : "mute")
               : on   ? "on"
                      : "off",
               on ? "off" : "on");
      M1(b, "setToolTip:", S(t));
    }
}

static void appset(void) {
  for (int i = 3; i >= 0; i--) {
    int want_ = ((shows >> i) & 1) && (i == 0 ? wifion : i == 1 ? st_bt : i == 2 ? st_eq : 1);
    char n[12];
    snprintf(n, 12, "HPCNapp%d", i);
    if (want_ && !ap_[i]) {
      if (pref(n, -1) < 0) pref(n, 4 - i);
      ap_[i] = mkitem(n, -1.0);
      id b = M0(ap_[i], "button");
      ML(b, "setTag:", i);
      M1(b, "setTarget:", del_);
      M1(b, "setAction:", sel("applet:"));
      ((long (*)(id, SEL, unsigned long))send_)(b, sel("sendActionOn:"), (1ul << 2) | (1ul << 4));
    } else if (!want_ && ap_[i]) {
      double p = pref(n, -1);
      M1(M0(cls("NSStatusBar"), "systemStatusBar"), "removeStatusItem:", ap_[i]);
      M0(ap_[i], "release");
      ap_[i] = 0;
      if (p >= 0) pref(n, p);
    }
  }
  appdraw();
}

static void m_appdraw(id s, SEL c, id a) {
  (void)s;
  (void)c;
  (void)a;
  appset();
}

static void *muter(void *v) {
  int c;
  free(run("symute", v ? "on\n" : "off\n", &c));
  if (c) onmain("appdraw:", "");
  poke = 1;
  return 0;
}

static void m_applet(id s, SEL c, id b) {
  (void)s;
  (void)c;
  long i = ((long (*)(id, SEL))send_)(b, sel("tag"));
  id e = M0(app, "currentEvent");
  int right = e && ((unsigned long (*)(id, SEL))send_)(e, sel("type")) == 4;
  if (i < 0 || i > 3) return;
  if (i == 3) {
    if (right) {
      settings("snd");
      return;
    }
    st_mute = !st_mute;
    appdraw();
    pthread_t t;
    if (!pthread_create(&t, 0, muter, (void *)(long)st_mute)) pthread_detach(t);
    return;
  }
  if (!right) {
    settings(i == 0 ? "wifi" : i == 1 ? "blue" : "syeq");
    return;
  } // same tile the popup uses, so reconnecting to the last network or device works the same
  char j[200];
  snprintf(
      j, 200,
      "hp.shown(false);setTimeout(()=>{const t=document.querySelector('.ci[aria-label=\"%s\"]');t&&t.click()},700)",
      apn[i]);
  M2(web, "evaluateJavaScript:completionHandler:", S(j), 0);
}

static int muted(void) {
  typedef struct {
    unsigned sel, scope, el;
  } Pa;

  static int (*get)(unsigned, const Pa *, unsigned, const void *, unsigned *, void *);
  if (!get) {
    void *ca = dlopen("/System/Library/Frameworks/CoreAudio.framework/CoreAudio", RTLD_NOW);
    if (ca) get = dlsym(ca, "AudioObjectGetPropertyData");
    if (!get) return -1;
  }
  Pa d = {'dOut', 'glob', 0}, m = {'mute', 'outp', 0};
  unsigned dev = 0, on = 0, z = 4;
  if (get(1, &d, 0, 0, &z, &dev) || !dev) return -1;
  z = 4;
  return get(dev, &m, 0, 0, &z, &on) ? 0 : on != 0;
}

static void *appwatch(void *v) {
  (void)v;
  int force = 1;
  for (int n = 0;; n++) {
    int c, ch = 0;
    char *o;
    if (shows & 8) {
      int x = muted();
      if (x >= 0) {
        ch |= x != st_mute;
        st_mute = x;
      }
    }
    if (shows & 4) {
      char f[PATH_MAX + 8], l[80];
      const char *h = getenv("HOME");
      snprintf(f, sizeof f, "%s/Library/Application Support/HP WiFi/eq", h ? h : "");
      FILE *q = fopen(f, "r");
      int x = 0;
      if (q) {
        while (fgets(l, 80, q))
          if (!strncmp(l, "on", 2) && (l[2] == ' ' || l[2] == '\t')) x = atoi(l + 3) != 0 || !strncmp(l + 3, "on", 2);
        fclose(q);
      }
      ch |= x != st_eq;
      st_eq = x;
    }
    if ((shows & 2) && (n % 4 == 0 || force)) {
      o = run_("btstatus", "", &c);
      int x = !strncmp(o, "on", 2);
      ch |= x != st_bt;
      st_bt = x;
      free(o);
    }
    if (ch) onmain("appdraw:", "");
    for (int k = 0; k < 8 && poke != 1; k++) usleep(500000);
    force = poke > 0;
    if (poke == 1) usleep(200000);
    if (poke > 0) poke--;
  }
  return 0;
}
