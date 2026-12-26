// hpnet - creates VPN services and starts or stops them with Apple's SystemConfiguration calls.
// Service layout follows macosvpn (MIT, (c) 2014-2019 halo, github.com/halo/macosvpn).
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
typedef const void *T;
typedef unsigned char B;
typedef unsigned int U;
static void *cf, *sc, *se;

static void *f(void *h, const char *n) {
  void *p = dlsym(h, n);
  if (!p) {
    printf("This version of macOS is missing %s.\n", n);
    exit(1);
  }
  return p;
}

#define K(n) (*(T *)f(sc, n))

static T S(const char *s) {
  return ((T(*)(T, const char *, U))f(cf, "CFStringCreateWithCString"))(0, s, 0x08000100);
}

static void C(T s, char *b, long n) {
  b[0] = 0;
  if (s) ((B(*)(T, char *, long, U))f(cf, "CFStringGetCString"))(s, b, n, 0x08000100);
}

static T D(void) {
  return ((T(*)(T, long, T, T))f(cf, "CFDictionaryCreateMutable"))(0, 0, f(cf, "kCFTypeDictionaryKeyCallBacks"),
                                                                   f(cf, "kCFTypeDictionaryValueCallBacks"));
}

static void set(T d, T k, T v) {
  ((void (*)(T, T, T))f(cf, "CFDictionarySetValue"))(d, k, v);
}

static int err(const char *m) {
  printf("%s (%s)\n", m, ((const char *(*)(int))f(sc, "SCErrorString"))(((int (*)(void))f(sc, "SCError"))()));
  return 1;
}

typedef struct {
  U tag, len;
  void *data;
} Attr;

typedef struct {
  U n;
  Attr *a;
} List;

static int secret(const char *label, const char *svc, const char *acct, const char *desc,
                  const char *pw) { // System keychain, readable only by the macOS VPN programs
  T kc = 0, acc = 0;
  if (((int (*)(const char *, T *))f(se, "SecKeychainOpen"))("/Library/Keychains/System.keychain", &kc)) return 1;
  T arr = ((T(*)(T, long, T))f(cf, "CFArrayCreateMutable"))(0, 0, f(cf, "kCFTypeArrayCallBacks"));
  const char *ap[] = {"/System/Library/Frameworks/SystemConfiguration.framework/Versions/A/Helpers/SCHelper",
                      "/System/Library/CoreServices/SystemUIServer.app",
                      "/System/Library/CoreServices/ControlCenter.app",
                      "/usr/sbin/pppd",
                      "/usr/sbin/racoon",
                      "/usr/libexec/configd",
                      "/usr/libexec/nesessionmanager",
                      "/usr/libexec/neagent"};
  for (size_t i = 0; i < sizeof ap / sizeof *ap; i++) {
    T a = 0;
    if (!access(ap[i], F_OK) &&
        !((int (*)(const char *, T *))f(se, "SecTrustedApplicationCreateFromPath"))(ap[i], &a) && a)
      ((void (*)(T, T))f(cf, "CFArrayAppendValue"))(arr, a);
  }
  if (((int (*)(T, T, T *))f(se, "SecAccessCreate"))(S("VPN password"), arr, &acc)) return 1;
  Attr a[] = {{'labl', (U)strlen(label), (void *)label},
              {'acct', (U)strlen(acct), (void *)acct},
              {'svce', (U)strlen(svc), (void *)svc},
              {'desc', (U)strlen(desc), (void *)desc}};
  List l = {4, a};
  return ((int (*)(U, List *, U, const void *, T, T, T *))f(se, "SecKeychainItemCreateFromContent"))(
      'genp', &l, (U)strlen(pw), pw, kc, acc, 0);
}

static int add(const char *file) { // file: kind, name, server, user, password, secret, group
  char v[7][512] = {{0}};
  FILE *h = fopen(file, "r");
  if (!h) {
    puts("Could not read the VPN details.");
    return 1;
  }
  for (int i = 0; i < 7 && fgets(v[i], 512, h); i++) v[i][strcspn(v[i], "\r\n")] = 0;
  fclose(h);
  int l2 = !strcmp(v[0], "l2tp");
  T pr = ((T(*)(T, T, T))f(sc, "SCPreferencesCreate"))(0, S("HP WiFi"), 0);
  if (!pr) return err("Could not open network settings.");
  if (!((B(*)(T, B))f(sc, "SCPreferencesLock"))(pr, 1)) return err("Network settings are busy. Try again.");
  T (*over)(T, T) = (T(*)(T, T))f(sc, "SCNetworkInterfaceCreateWithInterface");
  T i = over(K("kSCNetworkInterfaceIPv4"), l2 ? K("kSCNetworkInterfaceTypeL2TP") : K("kSCNetworkInterfaceTypeIPSec"));
  if (i && l2) i = over(i, K("kSCNetworkInterfaceTypePPP"));
  if (!i) return err("macOS does not offer this VPN type.");
  T s = ((T(*)(T, T))f(sc, "SCNetworkServiceCreate"))(pr, i);
  if (!s || !((B(*)(T))f(sc, "SCNetworkServiceEstablishDefaultConfiguration"))(s) ||
      !((B(*)(T, T))f(sc, "SCNetworkServiceSetName"))(s, S(v[1])))
    return err("Could not create the VPN.");
  char id[128], ss[140], xa[140];
  C(((T(*)(T))f(sc, "SCNetworkServiceGetServiceID"))(s), id, 128);
  snprintf(ss, 140, "%s.SS", id);
  snprintf(xa, 140, "%s.XAUTH", id);
  i = ((T(*)(T))f(sc, "SCNetworkServiceGetInterface"))(s);
  T ip = D(), c = D(), e = l2 ? D() : c;
  set(e, K("kSCPropNetIPSecAuthenticationMethod"), K("kSCValNetIPSecAuthenticationMethodSharedSecret"));
  set(e, K("kSCPropNetIPSecSharedSecretEncryption"), K("kSCValNetIPSecSharedSecretEncryptionKeychain"));
  set(e, K("kSCPropNetIPSecSharedSecret"), S(ss));
  if (v[6][0]) {
    set(e, K("kSCPropNetIPSecLocalIdentifier"), S(v[6]));
    set(e, K("kSCPropNetIPSecLocalIdentifierType"), K("kSCValNetIPSecLocalIdentifierTypeKeyID"));
  }
  if (l2) {
    set(c, K("kSCPropNetPPPCommRemoteAddress"), S(v[2]));
    set(c, K("kSCPropNetPPPAuthName"), S(v[3]));
    set(c, K("kSCPropNetPPPAuthPassword"), S(id));
    set(c, K("kSCPropNetPPPAuthPasswordEncryption"), K("kSCValNetPPPAuthPasswordEncryptionKeychain"));
    int one = 1;
    set(ip, K("kSCPropNetIPv4ConfigMethod"), K("kSCValNetIPv4ConfigMethodPPP"));
    set(ip, K("kSCPropNetOverridePrimary"), ((T(*)(T, long, const void *))f(cf, "CFNumberCreate"))(0, 9, &one));
  } else {
    set(c, K("kSCPropNetIPSecRemoteAddress"), S(v[2]));
    set(c, K("kSCPropNetIPSecXAuthName"), S(v[3]));
    set(c, K("kSCPropNetIPSecXAuthPassword"), S(xa));
    set(c, K("kSCPropNetIPSecXAuthPasswordEncryption"), K("kSCValNetIPSecXAuthPasswordEncryptionKeychain"));
    set(ip, K("kSCPropNetIPv4ConfigMethod"), K("kSCValNetIPv4ConfigMethodAutomatic"));
  }
  if (!((B(*)(T, T))f(sc, "SCNetworkInterfaceSetConfiguration"))(i, c)) return err("Could not save the VPN server.");
  if (l2 &&
      !((B(*)(T, T, T))f(sc, "SCNetworkInterfaceSetExtendedConfiguration"))(i, K("kSCNetworkInterfaceTypeIPSec"), e))
    return err("Could not save the shared secret.");
  T p = ((T(*)(T, T))f(sc, "SCNetworkServiceCopyProtocol"))(s, K("kSCNetworkProtocolTypeIPv4"));
  if (!p || !((B(*)(T, T))f(sc, "SCNetworkProtocolSetConfiguration"))(p, ip))
    return err("Could not save the VPN address settings.");
  T set_ = ((T(*)(T))f(sc, "SCNetworkSetCopyCurrent"))(pr);
  if (!set_ || !((B(*)(T, T))f(sc, "SCNetworkSetAddService"))(set_, s)) return err("Could not add the VPN.");
  if (secret(v[1], l2 ? id : xa, l2 ? v[3] : "", l2 ? "PPP Password" : "IPSec XAuth Password", v[4]) ||
      secret(v[1], ss, "", "IPSec Shared Secret", v[5])) {
    puts("The VPN password could not be saved in the System keychain.");
    return 1;
  }
  if (!((B(*)(T))f(sc, "SCPreferencesCommitChanges"))(pr) || !((B(*)(T))f(sc, "SCPreferencesApplyChanges"))(pr))
    return err("Could not save the VPN.");
  return 0;
}

int main(int n, char **a) {
  cf = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", 1);
  sc = dlopen("/System/Library/Frameworks/SystemConfiguration.framework/SystemConfiguration", 1);
  se = dlopen("/System/Library/Frameworks/Security.framework/Security", 1);
  if (!cf || !sc || !se || n < 3) return 1;
  if (!strcmp(a[1], "add")) return add(a[2]);
  T c = ((T(*)(T, T, T, T))f(sc, "SCNetworkConnectionCreateWithServiceID"))(0, S(a[2]), 0, 0);
  if (!c) return err("That VPN was not found.");
  if (!strcmp(a[1], "start"))
    return ((B(*)(T, T, B))f(sc, "SCNetworkConnectionStart"))(c, 0, 1) ? 0 : err("The VPN did not start.");
  if (!strcmp(a[1], "stop"))
    return ((B(*)(T, B))f(sc, "SCNetworkConnectionStop"))(c, 1) ? 0 : err("The VPN did not stop.");
  return 1;
}
