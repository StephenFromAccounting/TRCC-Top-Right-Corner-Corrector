// hpbt - Bluetooth helper for HP Bluetooth. Classic devices use IOBluetooth (same calls as blueutil, MIT, (c) Ivan
// Kuchin, github.com/toy/blueutil); Low Energy devices use CoreBluetooth, where macOS itself does the pairing when a
// protected value is read.
#include <dlfcn.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
typedef void *id;
typedef void *SEL;
typedef unsigned int U;
static id (*cls)(const char *);
static SEL (*sel)(const char *);
static void *snd, *bt, *cf;
static id (*mk)(id, const char *, size_t);
static void (*reg)(id);
static signed char (*addm)(id, SEL, void *, const char *);
#define M0(o, s) ((id(*)(id, SEL))snd)((id)(o), sel(s))
#define M1(o, s, a) ((id(*)(id, SEL, id))snd)((id)(o), sel(s), (id)(a))
#define M2(o, s, a, b) ((id(*)(id, SEL, id, id))snd)((id)(o), sel(s), (id)(a), (id)(b))
#define I0(o, s) ((int (*)(id, SEL))snd)((id)(o), sel(s))
#define B0(o, s) ((signed char (*)(id, SEL))snd)((id)(o), sel(s))
#define N(o) ((long (*)(id, SEL))snd)((id)(o), sel("count"))
#define AT(o, i) ((id(*)(id, SEL, long))snd)((id)(o), sel("objectAtIndex:"), (long)(i))
#define MB(o, s, b) ((void (*)(id, SEL, signed char))snd)((id)(o), sel(s), (b))

static id S(const char *c) {
  return M1(cls("NSString"), "stringWithUTF8String:", c);
}

static void *sym(void *h, const char *n) {
  void *p = dlsym(h, n);
  if (!p) {
    printf("This version of macOS is missing %s.\n", n);
    exit(1);
  }
  return p;
}

static void put(id s) {
  const char *t = s ? ((const char *(*)(id, SEL))snd)(s, sel("UTF8String")) : "";
  for (; t && *t; t++) putchar(*t == '\t' || *t == '\n' || *t == '\r' ? ' ' : *t);
}

static void spin(double t) {
  ((int (*)(id, double, unsigned char))sym(cf, "CFRunLoopRunInMode"))(*(id *)sym(cf, "kCFRunLoopDefaultMode"), t, 0);
}

static void quit(void) {
  ((void (*)(void *))sym(cf, "CFRunLoopStop"))(((void *(*)(void))sym(cf, "CFRunLoopGetMain"))());
}

static int power(void) {
  return ((int (*)(void))sym(bt, "IOBluetoothPreferenceGetControllerPowerState"))();
}

static int disc(void) {
  return ((int (*)(void))sym(bt, "IOBluetoothPreferenceGetDiscoverableState"))();
}

static int set(const char *fn, int (*get)(void), int v) {
  if (get() == v) return 0;
  ((void (*)(int))sym(bt, fn))(v);
  for (int i = 0; i < 100; i++) {
    usleep(100000);
    if (get() == v) return 0;
  }
  return 1;
}

static id dev(const char *a) {
  id d = M1(cls("IOBluetoothDevice"), "deviceWithAddressString:", S(a));
  if (!d) {
    puts("That device was not found.");
    exit(1);
  }
  return d;
}

static void line(const char *k, id d) {
  printf("%s\t", k);
  put(M0(d, "addressString"));
  int c = B0(d, "isConnected");
  signed char r = c ? ((signed char (*)(id, SEL))snd)(d, sel("rawRSSI")) : 127;
  printf("\t%s\t%d\t%u\t%u\t", c ? "on" : "off", r == 127 ? 0 : r, ((U(*)(id, SEL))snd)(d, sel("deviceClassMajor")),
         ((U(*)(id, SEL))snd)(d, sel("deviceClassMinor")));
  put(M0(d, "nameOrAddress"));
  putchar('\n');
  fflush(stdout);
}

// ---- classic scan and pairing
static int done = -1;

static void q_found(id s, SEL c, id q, id d) {
  (void)s;
  (void)c;
  (void)q;
  if (!B0(d, "isPaired")) line("classic", d);
}

static void q_name(id s, SEL c, id q, id d, U n) {
  (void)n;
  q_found(s, c, q, d);
}

static void q_end(id s, SEL c, id q, int e, signed char a) {
  (void)s;
  (void)c;
  (void)a;
  if (!e) M0(q, "start");
}

static void p_end(id s, SEL c, id p, int e) {
  (void)s;
  (void)c;
  (void)p;
  done = e;
  quit();
}

static int ask(char *b, int n) {
  fflush(stdout);
  if (!fgets(b, n, stdin)) return 0;
  b[strcspn(b, "\r\n")] = 0;
  return 1;
}

static void p_pin(id s, SEL c, id p) {
  (void)s;
  (void)c;
  char b[20];
  puts("askpin");

  struct {
    unsigned char d[16];
  } pin;

  memset(&pin, 0, 16);
  if (!ask(b, 18) || !b[0]) {
    M0(p, "stop");
    done = 1;
    quit();
    return;
  }
  size_t n = strlen(b);
  if (n > 16) n = 16;
  memcpy(pin.d, b, n);
  ((void (*)(id, SEL, unsigned long, void *))snd)(p, sel("replyPINCode:PINCode:"), n, &pin);
}

static void p_conf(id s, SEL c, id p, U v) {
  (void)s;
  (void)c;
  char b[8];
  printf("confirm\t%06u\n", v);
  int y = ask(b, 8) && !strcmp(b, "yes");
  MB(p, "replyUserConfirmation:", (signed char)y);
}

static void p_key(id s, SEL c, id p, U v) {
  (void)s;
  (void)c;
  (void)p;
  printf("showkey\t%06u\n", v);
  fflush(stdout);
}

// ---- Low Energy scan and pairing
static id mgr, keep, want;
static const char *lead;
static int left, locked;

static void c_state(id s, SEL c, id m) {
  (void)s;
  (void)c;
  long st = ((long (*)(id, SEL))snd)(m, sel("state"));
  if (st == 3) {
    puts("denied");
    fflush(stdout);
  }
  if (st != 5) return;
  if (!lead) {
    M2(m, "scanForPeripheralsWithServices:options:", 0, 0);
    return;
  }
  id u = M1(M0(cls("NSUUID"), "alloc"), "initWithUUIDString:", S(lead));
  if (!u) {
    done = 1;
    quit();
    return;
  }
  id l = M1(m, "retrievePeripheralsWithIdentifiers:", M1(cls("NSArray"), "arrayWithObject:", u));
  if (!N(l)) {
    done = 1;
    quit();
    return;
  }
  want = M0(AT(l, 0), "retain");
  M1(want, "setDelegate:", s);
  M2(m, "connectPeripheral:options:", want, 0);
}

static void c_found(id s, SEL c, id m, id p, id ad, id r) {
  (void)s;
  (void)c;
  (void)m;
  id n = M1(ad, "objectForKey:", S("kCBAdvDataLocalName"));
  if (!n) n = M0(p, "name");
  if (!n || !((unsigned long (*)(id, SEL))snd)(n, sel("length"))) return;
  id k = M0(M0(p, "identifier"), "UUIDString");
  if (((signed char (*)(id, SEL, id))snd)(keep, sel("containsObject:"), k)) return;
  M1(keep, "addObject:", k);
  id sv = M1(ad, "objectForKey:", S("kCBAdvDataServiceUUIDs"));
  int hid = 0;
  for (long i = 0; sv && i < N(sv); i++) {
    const char *x = ((const char *(*)(id, SEL))snd)(M0(AT(sv, i), "UUIDString"), sel("UTF8String"));
    if (x && !strcmp(x, "1812")) hid = 1;
  }
  printf("le\t");
  put(k);
  printf("\toff\t%d\t%d\t0\t", I0(r, "intValue"), hid ? 5 : 0);
  put(n);
  putchar('\n');
  fflush(stdout);
}

static void c_conn(id s, SEL c, id m, id p) {
  (void)s;
  (void)c;
  (void)m;
  M1(p, "discoverServices:", 0);
}

static void c_fail(id s, SEL c, id m, id p, id e) {
  (void)s;
  (void)c;
  (void)m;
  (void)p;
  (void)e;
  done = 1;
  quit();
}

static void c_svcs(id s, SEL c, id p, id e) {
  (void)s;
  (void)c;
  (void)e;
  id l = M0(p, "services");
  left = (int)N(l);
  if (!left) {
    done = 0;
    quit();
  }
  for (long i = 0; i < N(l); i++) M2(p, "discoverCharacteristics:forService:", 0, AT(l, i));
}

static void c_chars(id s, SEL c, id p, id v, id e) {
  (void)s;
  (void)c;
  (void)e;
  left--;
  id l = M0(v, "characteristics");
  for (long i = 0; l && i < N(l); i++) {
    id x = AT(l, i);
    if (((unsigned long (*)(id, SEL))snd)(x, sel("properties")) & 2) {
      left++;
      M1(p, "readValueForCharacteristic:", x);
    }
  }
  if (left <= 0) {
    done = 0;
    quit();
  }
}

static void c_val(id s, SEL c, id p, id x, id e) {
  (void)s;
  (void)c;
  (void)p;
  (void)x;
  if (e) locked++;
  if (--left <= 0) {
    done = locked ? 2 : 0;
    quit();
  }
}

static id delegate(void) {
  id C = mk(cls("NSObject"), "HPBT", 0);
  addm(C, sel("deviceInquiryDeviceFound:device:"), q_found, "v@:@@");
  addm(C, sel("deviceInquiryDeviceNameUpdated:device:devicesRemaining:"), q_name, "v@:@@I");
  addm(C, sel("deviceInquiryComplete:error:aborted:"), q_end, "v@:@ic");
  addm(C, sel("devicePairingFinished:error:"), p_end, "v@:@i");
  addm(C, sel("devicePairingPINCodeRequest:"), p_pin, "v@:@");
  addm(C, sel("devicePairingUserConfirmationRequest:numericValue:"), p_conf, "v@:@I");
  addm(C, sel("devicePairingUserPasskeyNotification:passkey:"), p_key, "v@:@I");
  addm(C, sel("centralManagerDidUpdateState:"), c_state, "v@:@");
  addm(C, sel("centralManager:didDiscoverPeripheral:advertisementData:RSSI:"), c_found, "v@:@@@@");
  addm(C, sel("centralManager:didConnectPeripheral:"), c_conn, "v@:@@");
  addm(C, sel("centralManager:didFailToConnectPeripheral:error:"), c_fail, "v@:@@@");
  addm(C, sel("peripheral:didDiscoverServices:"), c_svcs, "v@:@@");
  addm(C, sel("peripheral:didDiscoverCharacteristicsForService:error:"), c_chars, "v@:@@@");
  addm(C, sel("peripheral:didUpdateValueForCharacteristic:error:"), c_val, "v@:@@@");
  reg(C);
  return M0(M0(C, "alloc"), "init");
}

static void le(id d) {
  dlopen("/System/Library/Frameworks/CoreBluetooth.framework/CoreBluetooth", RTLD_NOW | RTLD_GLOBAL);
  keep = M0(M0(cls("NSMutableSet"), "alloc"), "init");
  mgr = M2(M0(cls("CBCentralManager"), "alloc"), "initWithDelegate:queue:", d, 0);
}

// ---- sound output
typedef struct {
  U sel, scope, el;
} Pa;

static int sound(const char *a, int change) {
  void *ca = dlopen("/System/Library/Frameworks/CoreAudio.framework/CoreAudio", RTLD_NOW);
  if (!ca) return 1;
  int (*gs)(U, Pa *, U, void *, U *) = sym(ca, "AudioObjectGetPropertyDataSize"),
                                  (*g)(U, Pa *, U, void *, U *, void *) = sym(ca, "AudioObjectGetPropertyData"),
                                  (*st)(U, Pa *, U, void *, U, const void *) = sym(ca, "AudioObjectSetPropertyData");
  char w[32];
  size_t i = 0;
  for (; a[i] && i < 31; i++) w[i] = a[i] == ':' ? '-' : (a[i] >= 'a' && a[i] <= 'z') ? a[i] - 32 : a[i];
  w[i] = 0;
  Pa l = {'dev#', 'glob', 0}, u = {'uid ', 'glob', 0}, o = {'stm#', 'outp', 0}, d = {'dOut', 'glob', 0},
     y = {'sOut', 'glob', 0};
  U n = 0, ids[128];
  if (gs(1, &l, 0, 0, &n) || n > sizeof ids || g(1, &l, 0, 0, &n, ids)) return 1;
  U cur = 0, z = 4;
  g(1, &d, 0, 0, &z, &cur);
  for (U k = 0; k < n / 4; k++) {
    id s = 0;
    U m = sizeof s, q = 0;
    if (g(ids[k], &u, 0, 0, &m, &s) || !s) continue;
    const char *t = ((const char *(*)(id, SEL))snd)(M0(s, "uppercaseString"), sel("UTF8String"));
    if (!strstr(t, w) || gs(ids[k], &o, 0, 0, &q) || !q) continue;
    if (!change) {
      puts(ids[k] == cur ? "on" : "off");
      return 0;
    }
    int e = st(1, &d, 0, 0, 4, &ids[k]);
    st(1, &y, 0, 0, 4, &ids[k]);
    if (e) {
      puts("macOS refused to switch the sound.");
      return 1;
    }
    return 0;
  }
  if (change)
    puts("macOS isn't offering this device as a speaker. Connect it first.");
  else
    puts("none");
  return change;
}

int main(int n, char **a) {
  void *o = dlopen("/usr/lib/libobjc.A.dylib", RTLD_NOW);
  if (!o || n < 2) return 1;
  dlopen("/System/Library/Frameworks/Foundation.framework/Foundation", RTLD_NOW | RTLD_GLOBAL);
  cf = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", RTLD_NOW);
  bt = dlopen("/System/Library/Frameworks/IOBluetooth.framework/IOBluetooth", RTLD_NOW | RTLD_GLOBAL);
  if (!cf || !bt) return 1;
  cls = dlsym(o, "objc_getClass");
  sel = dlsym(o, "sel_registerName");
  snd = dlsym(o, "objc_msgSend");
  mk = dlsym(o, "objc_allocateClassPair");
  reg = dlsym(o, "objc_registerClassPair");
  addm = dlsym(o, "class_addMethod");
  M0(M0(cls("NSAutoreleasePool"), "alloc"), "init");
  const char *c = a[1], *x = n > 2 ? a[2] : "";
  if (!strcmp(c, "state")) {
    dlopen("/System/Library/Frameworks/CoreBluetooth.framework/CoreBluetooth", RTLD_NOW | RTLD_GLOBAL);
    id mc = cls("CBManager");
    if (mc) {
      long z = ((long (*)(id, SEL))snd)(mc, sel("authorization"));
      if (z == 1 || z == 2) {
        puts("denied");
        return 0;
      }
    }
    if (!((int (*)(void))sym(bt, "IOBluetoothPreferencesAvailable"))()) {
      puts("none");
      return 0;
    }
    printf("%s\n%s\n", power() ? "on" : "off", disc() ? "on" : "off");
    return 0;
  }
  if (!strcmp(c, "power")) return set("IOBluetoothPreferenceSetControllerPowerState", power, !strcmp(x, "on"));
  if (!strcmp(c, "disc")) return set("IOBluetoothPreferenceSetDiscoverableState", disc, !strcmp(x, "on"));
  if (!strcmp(c, "sound")) return sound(x, n > 3);
  if (!strcmp(c, "list")) {
    id l = M0(cls("IOBluetoothDevice"), "pairedDevices");
    for (long i = 0; l && i < N(l); i++) line("dev", AT(l, i));
    return 0;
  }
  if (!power()) {
    puts("Turn Bluetooth on first.");
    return 1;
  }
  if (!strcmp(c, "scan")) {
    id d = delegate(), q = M1(cls("IOBluetoothDeviceInquiry"), "inquiryWithDelegate:", d);
    MB(q, "setUpdateNewDeviceNames:", 1);
    M0(q, "start");
    le(d);
    spin(atof(x) > 0 ? atof(x) : 20);
    M0(q, "stop");
    M0(mgr, "stopScan");
    puts("end");
    return 0;
  }
  if (!strcmp(c, "pairle")) {
    lead = x;
    le(delegate());
    spin(60);
    printf("result\t%s\n", done == 0 ? "ok" : done == 2 ? "locked" : "fail");
    fflush(stdout);
    spin(3);
    return done != 0;
  }
  id d = dev(x);
  if (!strcmp(c, "pair")) {
    id g = delegate(), p = M1(cls("IOBluetoothDevicePair"), "pairWithDevice:", d);
    M1(p, "setDelegate:", g);
    int e = I0(p, "start");
    if (!e) spin(90);
    if (e || done) {
      if (!e && done < 0) M0(p, "stop");
      printf("result\tfail\t%d\n", e ? e : done);
      return 1;
    }
    I0(d, "openConnection");
    puts("result\tok");
    return 0;
  }
  if (!strcmp(c, "connect")) {
    if (!B0(d, "isConnected") && I0(d, "openConnection")) {
      puts("Could not connect. Make sure it's on, close by, and not connected to something else.");
      return 1;
    }
    return 0;
  }
  if (!strcmp(c, "disconnect")) {
    if (B0(d, "isConnected")) I0(d, "closeConnection");
    for (int i = 0; i < 30 && B0(d, "isConnected"); i++) spin(.1);
    return B0(d, "isConnected");
  }
  if (!strcmp(c, "forget")) {
    if (!((signed char (*)(id, SEL, SEL))snd)(d, sel("respondsToSelector:"), sel("remove"))) {
      puts("This version of macOS can't remove devices this way.");
      return 1;
    }
    M0(d, "remove");
    spin(1);
    return 0;
  }
  return 1;
}
