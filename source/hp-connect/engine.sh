#!/bin/bash
# TRCC engine. Saved networks are the same ones HP WiFi uses. Runs as the normal user. Passwords live in the Keychain, never in a file.
export PATH="${TESTPATH:-}/usr/bin:/bin:/usr/sbin:/sbin" LC_ALL="${TESTLC:-en_US.UTF-8}"
R="$(cd "$(dirname "$0")" && pwd)"
C="$R/rtw88ctl"
APP="$(cd "$R/../.." && pwd)"
EXE="$(basename "$APP" .app)"
DIR="$HOME/Library/Application Support/HP WiFi"
NAMES="$DIR/networks"
PAUSE="$DIR/paused"
SV="HP WiFi"
LD="$HOME/Library/LaunchAgents"
LAM="$LD/local.hp.connect.plist"
LAW="$LD/local.hp.connect11.plist"
case "$EXE" in *11)
  LA="$LAW"
  LX="$LAM"
  LN=local.hp.connect11
  ;;
*)
  LA="$LAM"
  LX="$LAW"
  LN=local.hp.connect
  ;;
esac
OLD="${ROOT:-}/Library/LaunchDaemons/local.hp.wifi.plist"
TAB="$(printf '\t')"
ST="${SHARESTATE:-/var/run/hpwifi.share}"
FW="${FWTOOL:-/usr/libexec/ApplicationFirewall/socketfilterfw}"
case "$1" in bt?*) exec /bin/bash "$R/btengine.sh" "${1#bt}" ;; sy?*) exec /bin/bash "$R/syengine.sh" "${1#sy}" ;; esac
mkdir -p "$DIR" 2>/dev/null
chmod 700 "$DIR"
stop() {
  echo "$*"; exit 1
}
on() { "$C" status 2>/dev/null | grep -q '^SSID:'; }
cur() { "$C" status 2>/dev/null | sed -n 's/^SSID:  *//p' | head -1; }
hex() { printf '%s' "$1" | xxd -p | tr -d '\n'; }
# The password goes to "security" as hex on its input, so it never shows in the process list.
key() { printf 'add-generic-password -U -a %s -s "%s" -l "%s" -T /usr/bin/security -X %s\n' "$(hex "$1")" "$SV" "$SV" "$(hex "$2")" | security -i >/dev/null 2>&1; }
has() { [ -f "$DIR/$1" ] && grep -qxF -- "$2" "$DIR/$1"; }
add() { has "$1" "$2" || printf '%s\n' "$2" >>"$DIR/$1"; }
del() {
  [ -f "$DIR/$1" ] || return 0
  grep -vxF -- "$2" "$DIR/$1" >"$DIR/$1.new"
  mv "$DIR/$1.new" "$DIR/$1"
}
keep() {
  [ -z "$2" ] || key "$1" "$2" || return 1
  {
    printf '%s\n' "$1"
    [ -f "$NAMES" ] && grep -vxF -- "$1" "$NAMES"
    true
  } >"$NAMES.new" && mv "$NAMES.new" "$NAMES"
}
known() { has networks "$1"; }
pw() { security find-generic-password -a "$(hex "$1")" -s "$SV" -w 2>/dev/null; }
join() {
  "$C" power on >/dev/null 2>&1
  on && "$C" disconnect >/dev/null 2>&1
  if [ -n "$2" ]; then "$C" connect "$1" "$2" >/dev/null 2>&1; else "$C" connect "$1" >/dev/null 2>&1; fi
}
scan() {
  "$C" power on >/dev/null 2>&1
  "$C" scan -w 12 2>&1
}
resume() {
  [ -f "$PAUSE" ] && mv "$PAUSE" "$PAUSE.off"
  true
}
rows() { sed -nE "s/^(.*[^ ]) +([0-9a-f]{2}:){5}[0-9a-f]{2} +(-?[0-9]+) dBm +([0-9]+) +(.*)$/\3$TAB\4$TAB\5$TAB\1/p" | sort -t "$TAB" -k1,1nr | awk -F "$TAB" '!s[$4]++'; }
nic() { ioreg -r -c RTW88PCIDevice -l 2>/dev/null | sed -n 's/.*"BSD Name" = "\(en[0-9]*\)".*/\1/p' | head -1; }
svc() { networksetup -listnetworkserviceorder 2>/dev/null | awk -v d="Device: $1)" '/^\(([0-9]+|\*)\) /{n=$0;sub(/^\([^)]*\) /,"",n)} index($0,d){print n;exit}'; }
oldnets() { [ -f "$OLD" ]; }
ipok() { printf '%s' "$1" | awk -F. 'NF!=4{exit 1}{for(i=1;i<=4;i++)if($i!~/^[0-9]+$/||$i>255||length($i)>3)exit 1}'; }
# One Mac password prompt per change; every argument is quoted.
admin() { osascript -e 'on run a' -e 'set c to ""' -e 'repeat with x in a' -e 'if contents of x is "AND" then' -e 'set c to c & " && "' -e 'else' -e 'set c to c & quoted form of x & " "' -e 'end if' -e 'end repeat' -e 'do shell script c with prompt "TRCC wants to change your network settings." with administrator privileges' -e 'end run' "$@" 2>&1 >/dev/null; }
why() { case "$1" in *-128* | "") echo "Nothing was changed." ;; *) printf '%s\n' "$1" | sed -e 's/^.*execution error: //' -e 's/ (-*[0-9]*)$//' | head -1 ;; esac; }
ask() { e="$(admin "$@")" || stop "$(why "$e")"; }
NS=networksetup
pref() { [ -f "$DIR/pref-$1" ]; }
remember() {
  s="$(cur)"
  [ -n "$s" ] && known "$s" && printf '%s\n' "$s" >"$DIR/last"
  true
}
# straight back to the network used last, or the newest saved one; the 20-second check then tries the others
rejoin() {
  pref noreconnect && return 0
  on && return 0
  s=""
  [ -f "$DIR/last" ] && read -r s <"$DIR/last"
  known "$s" || s="$(head -1 "$NAMES" 2>/dev/null)"
  [ -n "$s" ] && known "$s" && ! has noauto "$s" || return 0
  for t in 1 2; do
    "$C" status 2>/dev/null | grep -q '^Power: *on' || return 0
    join "$s" "$(pw "$s")" && return 0
    sleep "${GAP:-3}"
  done
  true
}
gate() {
  pref "$1" || return 0
  ask /usr/bin/true
}
older() { if pref legacy; then cat; else awk -F "$TAB" '$3!="TKIP"'; fi; } # TKIP networks are hidden unless "legacy" is on
loginfile() {                                                              # label, app name -> start that app at login
  mkdir -p "$LD"
  cat >"$LD/$1.plist" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict><key>Label</key><string>$1</string>
<key>ProgramArguments</key><array><string>$APP/Contents/MacOS/$EXE</string><string>--background</string></array>
<key>RunAtLoad</key><true/><key>LimitLoadToSessionType</key><string>Aqua</string></dict></plist>
P
  for f in "$LX" "$LD"/local.hp.wifiapp.plist "$LD"/local.hp.wifiapp11.plist "$LD"/local.hp.btapp.plist "$LD"/local.hp.btapp11.plist; do [ -f "$f" ] && mv "$f" "$DIR/login-$(basename "$f")"; done
  true
}
service() { if [ -n "$1" ]; then "$NS" -listallnetworkservices 2>/dev/null | sed '1d;s/^\*//' | grep -xF -- "$1"; else svc "$(nic)"; fi; }
tally() { # add traffic since last time to today's total
  n="$(nic)"
  [ -n "$n" ] || return
  t="$(netstat -ibn -I "$n" 2>/dev/null | awk '$3~/<Link/{printf "%.0f",$7+$10;exit}')"
  [ -n "$t" ] || return
  b="$(sysctl -n kern.boottime 2>/dev/null | sed 's/.*{ sec = \([0-9]*\).*/\1/')"
  lt=0
  lb=""
  [ -f "$DIR/usage.last" ] && read -r lt lb <"$DIR/usage.last"
  touch "$DIR/usage"
  d="$(date +%Y-%m-%d)"
  awk -v d="$d" -v t="$t" -v lt="${lt:-0}" -v same="$([ "$b" = "$lb" ] && echo 1)" 'BEGIN{x=(same&&t+0>=lt+0)?t-lt:t+0}{if($1==d){$2=sprintf("%.0f",$2+x);f=1}l[++n]=$1" "$2}END{if(!f)l[++n]=d" "sprintf("%.0f",x);s=n>40?n-39:1;for(i=s;i<=n;i++)print l[i]}' "$DIR/usage" >"$DIR/usage.new" && mv "$DIR/usage.new" "$DIR/usage" && echo "$t $b" >"$DIR/usage.last"
}

case "$1" in
  status) # power, ssid, rssi, channel, ip, old helper present, start at login
    s="$("$C" status 2>/dev/null)" || {
      echo "nodriver"; exit 0
    }
    g() { printf '%s\n' "$s" | sed -n "s/^$1:  *//p" | head -1; }
    n="$(nic)"
    ip=""
    [ -n "$n" ] && ip="$(ipconfig getifaddr "$n" 2>/dev/null)"
    printf '%s\n%s\n%s\n%s\n%s\n%s\n%s\n' "$(g Power)" "$(g SSID)" "$(g RSSI | tr -dc '0-9-')" "$(g Channel)" "$ip" "$(oldnets && echo old)" "$([ -f "$LA" ] && echo login)"
    ;;
  info) # everything the properties pages show, as name<TAB>value
    p() { printf '%s\t%s\n' "$1" "$2"; }
    s="$("$C" status 2>/dev/null)"
    g() { printf '%s\n' "$s" | sed -n "s/^$1:  *//p" | head -1; }
    me="$(g SSID)"
    p card "$(g Card)"
    p fw "$(g Firmware)"
    p mac "$(g MAC | tr a-f A-F)"
    p bssid "$(g BSSID)"
    p sec "$("$C" list 2>/dev/null | rows | awk -F "$TAB" -v m="$me" '$4==m{print $3;exit}')"
    p driver "$("$C" version 2>/dev/null | sed -n 's/^Driver:  *//p' | head -1)"
    n="$(nic)"
    if [ -n "$n" ]; then
      v="$(svc "$n")"
      i="$(networksetup -getinfo "$v" 2>/dev/null)"
      f="$(ifconfig "$n" 2>/dev/null)"
      h() { printf '%s\n' "$i" | sed -n "s/^$1: *//p" | head -1; }
      p dev "$n"
      p service "$v"
      p mode "$(printf '%s\n' "$i" | head -1 | grep -q '^Manual' && echo manual || echo dhcp)"
      p ip "$(ipconfig getifaddr "$n" 2>/dev/null)"
      p mask "$(h 'Subnet mask')"
      p gw "$(h Router)"
      p ll6 "$(printf '%s\n' "$f" | awk '/inet6 fe80/{print $2;exit}')"
      p mtu "$(printf '%s\n' "$f" | sed -n 's/.* mtu \([0-9]*\).*/\1/p' | head -1)"
      p gw6 "$(netstat -rn -f inet6 2>/dev/null | awk -v n="$n" '$1=="default"&&$4==n{print $2;exit}')"
      x="$(networksetup -getdnsservers "$v" 2>/dev/null | grep -E '^[0-9a-fA-F:.]+$' | tr '\n' ' ')"
      p dnsmode "$([ -n "$x" ] && echo manual || echo auto)"
      [ -n "$x" ] || x="$(scutil --dns 2>/dev/null | awk '/^resolver #1$/{f=1;next}/^resolver #2/{exit}f&&/nameserver/{printf "%s ",$3}')"
      p dns "${x% }"
    fi
    p firewall "$("$FW" --getglobalstate 2>/dev/null | grep -qi 'enabled' && echo on || echo off)"
    p stealth "$("$FW" --getstealthmode 2>/dev/null | grep -qiE 'enabled|is on' && echo on || echo off)"
    p lowdata "$([ -n "$n" ] && ifconfig "$n" 2>/dev/null | head -1 | grep -qw constrained && echo on || echo off)"
    p usage "$([ -f "$DIR/usage" ] && awk -v c="$(date -v-30d +%Y-%m-%d 2>/dev/null)" '$1>c{x+=$2}END{printf "%.0f",x}' "$DIR/usage" || echo 0)"
    ;;
  usage)
    [ -f "$DIR/usage" ] && cat "$DIR/usage"
    true
    ;;
  flags)
    for f in noauto nohidden; do [ -f "$DIR/$f" ] && sed "s/^/$f$TAB/" "$DIR/$f"; done
    true
    ;;
  flag)
    IFS= read -r f
    IFS= read -r s
    IFS= read -r v
    case "$f" in noauto | nohidden) ;; *) stop "unknown" ;; esac
    if [ "$v" = yes ]; then add "$f" "$s"; else del "$f" "$s"; fi
    echo ok
    ;;
  password)
    IFS= read -r s
    known "$s" || stop "“$s” is not saved."
    p="$(pw "$s")"
    [ -n "$p" ] || stop "No password is saved for “$s”."
    printf '%s\n' "$p"
    ;;
  save)
    IFS= read -r s
    IFS= read -r p
    [ -n "$s" ] || stop "Type a network name."
    if known "$s"; then [ -z "$p" ] || key "$s" "$p" || stop "The password could not be saved in the Keychain."; else keep "$s" "$p" || stop "The password could not be saved in the Keychain."; fi
    echo ok
    ;;
  scan) # The driver cannot search while connected. Then: show its last results, or (full) drop the connection, search and rejoin.
    IFS= read -r how
    me="$(cur)"
    back=0
    if [ -n "$me" ] && [ "$how" != full ]; then
      out="$("$C" list 2>/dev/null)" || stop "The Wi-Fi driver did not answer."
    elif [ -n "$me" ]; then
      known "$me" || stop "Save “$me” first, so it can reconnect after the search."
      k="$(pw "$me")"
      "$C" disconnect >/dev/null 2>&1
      sleep "${GAP:-1}"
      out="$(scan)"
      r=$?
      join "$me" "$k" || {
        sleep "${GAP:-2}"
        join "$me" "$k"
      } || back=1
      [ $r = 0 ] || [ $back = 1 ] || stop "The search did not work. Wi-Fi is connected again."
      [ $back = 0 ] || stop "Could not rejoin “$me”. It will keep trying by itself."
    else out="$(scan)" || stop "The search did not work. Try again in a moment."; fi
    printf '%s\n' "$out" | rows | older
    ;;
  saved)
    [ -f "$NAMES" ] && cat "$NAMES"
    true
    ;;
  join)
    gate authjoin
    IFS= read -r s
    IFS= read -r p
    IFS= read -r k
    [ -n "$s" ] || stop "Type a network name."
    join "$s" "$p" || stop "Could not join “$s”. Check the password and try again."
    resume
    [ "$k" = no ] || keep "$s" "$p" || stop "Joined “$s”, but the password could not be saved in the Keychain."
    echo ok
    ;;
  use)
    gate authjoin
    IFS= read -r s
    known "$s" || stop "“$s” is not saved."
    join "$s" "$(pw "$s")" || stop "Could not join “$s”. It may be out of range, or its password has changed."
    resume
    keep "$s" ""
    echo ok
    ;;
  forget)
    IFS= read -r s
    known "$s" || stop "“$s” is not saved."
    security delete-generic-password -a "$(hex "$s")" -s "$SV" >/dev/null 2>&1
    for f in networks noauto nohidden; do del $f "$s"; done
    [ "$(cur)" = "$s" ] && "$C" disconnect >/dev/null 2>&1
    echo ok
    ;;
  leave)
    gate authjoin
    : >"$PAUSE"
    "$C" disconnect >/dev/null 2>&1
    echo ok
    ;;
  off)
    gate authpower
    remember
    : >"$PAUSE"
    on && "$C" disconnect >/dev/null 2>&1
    "$C" power off >/dev/null 2>&1 || stop "Could not turn Wi-Fi off."
    echo ok
    ;;
  on)
    gate authpower
    pref noreconnect || resume
    "$C" power on >/dev/null 2>&1 || stop "Could not turn Wi-Fi on."
    echo ok
    ;;
  reconnect)
    rejoin
    echo ok
    ;;
  setip)
    IFS= read -r v
    IFS= read -r m
    IFS= read -r a
    IFS= read -r k
    IFS= read -r g
    v="$(service "$v")"
    [ -n "$v" ] || stop "macOS has no network service for this port."
    if [ "$m" = dhcp ]; then
      ask networksetup -setdhcp "$v"
    else
      ipok "$a" || stop "The IP address isn't valid."
      ipok "$k" || stop "The subnet mask isn't valid."
      ipok "$g" || stop "The router isn't valid."
      ask networksetup -setmanual "$v" "$a" "$k" "$g"
    fi
    echo ok
    ;;
  setdns)
    IFS= read -r v
    IFS= read -r m
    IFS= read -r a
    IFS= read -r b
    v="$(service "$v")"
    [ -n "$v" ] || stop "macOS has no network service for this port."
    if [ "$m" = auto ]; then
      ask networksetup -setdnsservers "$v" Empty
    else
      ipok "$a" || stop "The first DNS server isn't valid."
      [ -z "$b" ] || ipok "$b" || stop "The second DNS server isn't valid."
      if [ -n "$b" ]; then ask networksetup -setdnsservers "$v" "$a" "$b"; else ask networksetup -setdnsservers "$v" "$a"; fi
    fi
    echo ok
    ;;
  renew)
    IFS= read -r n
    [ -n "$n" ] || n="$(nic)"
    case "$n" in en[0-9]*) ;; *) stop "That port was not found." ;; esac
    ask ipconfig set "$n" DHCP
    echo ok
    ;;
  lowdata)
    IFS= read -r m
    n="$(nic)"
    [ -n "$n" ] || stop "The Wi-Fi driver did not answer."
    if [ "$m" = on ]; then ask ifconfig "$n" constrained; else ask ifconfig "$n" -constrained; fi
    echo ok
    ;;
  eth) # wired ports: service, port, on/off, connected, ip, mode, mask, router, dns mode, dns, mac
    w="$(nic)"
    "$NS" -listnetworkserviceorder 2>/dev/null | awk '/^\(([0-9]+|\*)\) /{o=(substr($0,2,1)=="*")?"off":"on";n=$0;sub(/^\([^)]*\) /,"",n)} /Device: en[0-9]+\)/{d=$0;sub(/.*Device: /,"",d);sub(/\).*/,"",d);print d"\t"o"\t"n}' | while IFS="$TAB" read -r d o v; do
      [ "$d" = "$w" ] && continue
      f="$(ifconfig "$d" 2>/dev/null)"
      i="$("$NS" -getinfo "$v" 2>/dev/null)"
      h() { printf '%s\n' "$i" | sed -n "s/^$1: *//p" | head -1; }
      x="$("$NS" -getdnsservers "$v" 2>/dev/null | grep -E '^[0-9a-fA-F:.]+$' | tr '\n' ' ')"
      printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$v" "$d" "$o" "$(printf '%s' "$f" | grep -q 'status: active' && echo yes || echo no)" "$(ipconfig getifaddr "$d" 2>/dev/null)" "$(printf '%s\n' "$i" | head -1 | grep -q '^Manual' && echo manual || echo dhcp)" "$(h 'Subnet mask')" "$(h Router)" "$([ -n "$x" ] && echo manual || echo auto)" "${x% }" "$(printf '%s\n' "$f" | awk '/ether /{print toupper($2);exit}')"
    done
    ;;
  port)
    IFS= read -r v
    IFS= read -r m
    v="$(service "$v")"
    [ -n "$v" ] || stop "That port was not found."
    case "$m" in on | off) ;; *) stop "unknown" ;; esac
    ask networksetup -setnetworkserviceenabled "$v" "$m"
    echo ok
    ;;
  proxy)
    IFS= read -r v
    v="$(service "$v")"
    [ -n "$v" ] || stop "macOS has no network service for this port."
    printf 'service\t%s\n' "$v"
    g() { "$NS" "$2" "$v" 2>/dev/null | awk -F': ' -v k="$1" '/^Enabled/{e=$2}/^(Server|URL)/{s=$2}/^Port/{p=$2}END{if(s=="(null)")s="";print k"\t"(e=="Yes"?"on":"off")"\t"s"\t"(p=="0"?"":p)}'; }
    g web -getwebproxy
    g secure -getsecurewebproxy
    g socks -getsocksfirewallproxy
    g pac -getautoproxyurl
    printf 'auto\t%s\n' "$("$NS" -getproxyautodiscovery "$v" 2>/dev/null | grep -qi ': on' && echo on || echo off)"
    printf 'bypass\t%s\n' "$("$NS" -getproxybypassdomains "$v" 2>/dev/null | grep -v "There aren't" | tr '\n' ' ' | sed 's/ $//')"
    ;;
  setproxy)
    IFS= read -r v
    v="$(service "$v")"
    [ -n "$v" ] || stop "macOS has no network service for this port."
    IFS= read -r k
    IFS= read -r m
    IFS= read -r a
    IFS= read -r p
    case "$m" in on | off) ;; *) stop "unknown" ;; esac
    case "$k" in web) c=webproxy ;; secure) c=securewebproxy ;; socks) c=socksfirewallproxy ;; pac)
      if [ "$m" = off ]; then ask networksetup -setautoproxystate "$v" off; else
        case "$a" in http://* | https://* | file://*) ;; *) stop "The script address must start with http:// or https://" ;; esac
        ask networksetup -setautoproxyurl "$v" "$a" AND networksetup -setautoproxystate "$v" on
      fi
      echo ok; exit 0
      ;;
    auto)
      ask networksetup -setproxyautodiscovery "$v" "$m"
      echo ok; exit 0
      ;;
    bypass)
      set -f
      set -- $a
      [ $# -gt 0 ] || set -- Empty
      ask networksetup -setproxybypassdomains "$v" "$@"
      echo ok; exit 0
      ;;
    *) stop "unknown" ;; esac
    if [ "$m" = off ]; then
      ask networksetup "-set${c}state" "$v" off
    else
      case "$a" in '' | -* | *[!A-Za-z0-9.:_-]*) stop "Type the proxy server's address." ;; esac
      case "$p" in '' | *[!0-9]*) stop "Type the port number." ;; esac
      [ "$p" -ge 1 ] && [ "$p" -le 65535 ] || stop "The port must be between 1 and 65535."
      ask networksetup "-set$c" "$v" "$a" "$p" AND networksetup "-set${c}state" "$v" on
    fi
    echo ok
    ;;
  fw)
    t() { "$FW" "$1" 2>/dev/null; }
    y() { grep -qiE 'enabled|is on|state = [12]' && echo on || echo off; }
    printf 'global\t%s\n' "$(t --getglobalstate | y)"
    printf 'block\t%s\n' "$(t --getblockall | grep -viE 'disabled|is off' | grep -qiE 'enabled|is on|block all' && echo on || echo off)"
    printf 'stealth\t%s\n' "$(t --getstealthmode | y)"
    x="$(t --getallowsigned)"
    printf 'signed\t%s\n' "$(printf '%s\n' "$x" | grep -i 'built-in' | y)"
    printf 'signedapp\t%s\n' "$(printf '%s\n' "$x" | grep -i 'downloaded' | y)"
    "$FW" --listapps 2>/dev/null | sed -nE -e 's/^ *[0-9]+ : +(.*[^ ]) *$/\1/p' -e 's/^ *(.*[^ ]) +\(state: *[0-9]+\) *$/\1/p' | while IFS= read -r a; do
      p="$a"
      case "$a" in /*) ;; *)
        p=""
        for d in /Applications "$HOME/Applications" /System/Applications /System/Applications/Utilities /System/Library/CoreServices /usr/libexec /usr/sbin /usr/bin; do [ -e "$d/$a" ] && {
          p="$d/$a"; break
        }; done
        [ -n "$p" ] || p="$(mdfind "kMDItemFSName == \"$(printf '%s' "$a" | tr -d '"\\')\"" 2>/dev/null | head -1)"
        ;;
      esac
      printf 'app\t%s\t%s\t%s\n' "$(basename "$a" .app)" "$p" "$([ -n "$p" ] && { "$FW" --getappblocked "$p" 2>/dev/null | grep -viE 'permitted|not blocked|is allowed' | grep -qi 'block' && echo block || echo allow; })"
    done
    ;;
  setfw)
    IFS= read -r k
    IFS= read -r m
    case "$m" in on | off) ;; *) stop "unknown" ;; esac
    case "$k" in global) c=--setglobalstate ;; block) c=--setblockall ;; stealth) c=--setstealthmode ;; signed) c=--setallowsigned ;; signedapp) c=--setallowsignedapp ;; *) stop "unknown" ;; esac
    if [ "$k$m" = blockon ] || [ "$k$m" = stealthon ]; then ask "$FW" --setglobalstate on AND "$FW" $c on; else ask "$FW" $c "$m"; fi
    echo ok
    ;;
  fwapp)
    IFS= read -r p
    IFS= read -r m
    [ -e "$p" ] || stop "That app was not found."
    case "$m" in allow) ask "$FW" --unblockapp "$p" ;; block) ask "$FW" --blockapp "$p" ;; remove) ask "$FW" --remove "$p" ;; *) stop "unknown" ;; esac
    echo ok
    ;;
  fwadd)
    p="$(osascript -e 'POSIX path of (choose file with prompt "Choose an app to add to the firewall:" of type {"com.apple.application-bundle"} default location (path to applications folder))' 2>/dev/null)" || {
      echo ok; exit 0
    }
    p="${p%/}"
    [ -e "$p" ] || stop "That app was not found."
    ask "$FW" --add "$p" AND "$FW" --unblockapp "$p"
    echo ok
    ;;
  vpn)
    scutil --nc list 2>/dev/null | sed -nE "s/^[* ]*\(([A-Za-z ]+)\) +([0-9A-Fa-f-]{36}) [^\"]*\"(.*)\" +\[([^]]*)\].*$/\2$TAB\1$TAB\4$TAB\3/p" | awk -F "$TAB" '$3~/L2TP|IPSec|VPN/'
    true
    ;;
  vpnadd)
    IFS= read -r k
    IFS= read -r v
    IFS= read -r a
    IFS= read -r u
    IFS= read -r p
    IFS= read -r x
    IFS= read -r g
    case "$k" in l2tp | ipsec) ;; *) stop "unknown" ;; esac
    [ -n "$v" ] || stop "Type a name for the VPN."
    [ -n "$a" ] || stop "Type the server address."
    [ -n "$u" ] || stop "Type your user name."
    [ -n "$p" ] || stop "Type your password."
    [ -n "$x" ] || stop "Type the shared secret."
    "$NS" -listallnetworkservices 2>/dev/null | sed 's/^\*//' | grep -qxF -- "$v" && stop "That name is already used."
    f="$(
      umask 077
      mktemp "$DIR/vpn.XXXXXX"
    )" || stop "Could not save the VPN."
    printf '%s\n' "$k" "$v" "$a" "$u" "$p" "$x" "$g" >"$f"
    e="$(admin /bin/bash "$R/root.sh" vpn-add "$f")"
    r=$?
    rm -f "$f"
    [ $r = 0 ] || stop "$(why "$e")"
    echo ok
    ;;
  vpndel)
    IFS= read -r i
    IFS= read -r v
    ask /bin/bash "$R/root.sh" vpn-del "$v" "$i"
    echo ok
    ;;
  vpnon)
    IFS= read -r i
    o="$("$R/hpnet" start "$i" 2>&1)" || scutil --nc start "$i" >/dev/null 2>&1 || stop "${o:-The VPN did not start.}"
    for t in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
      s="$(scutil --nc status "$i" 2>/dev/null | head -1)"
      [ "$s" = Connected ] && {
        echo ok; exit 0
      }
      [ "$t" -gt 3 ] && [ "$s" = Disconnected ] && stop "The VPN server refused or did not answer. Check the server, user name, password and shared secret."
      sleep "${GAP:-1}"
    done
    stop "The VPN server did not answer in time."
    ;;
  vpnoff)
    IFS= read -r i
    "$R/hpnet" stop "$i" >/dev/null 2>&1 || scutil --nc stop "$i" >/dev/null 2>&1 || stop "The VPN did not stop."
    echo ok
    ;;
  share)
    if [ -f "$ST" ]; then
      read -r u d <"$ST"
      printf 'on\t%s\n' "$d"
    else echo off; fi
    [ -f /var/db/dhcpd_leases ] && awk -F= '/^\{/{n=i=""}/name=/{n=$2}/ip_address=/{i=$2}/^\}/{if(i~/^192\.168\.137\./)print "client\t"n"\t"i}' /var/db/dhcpd_leases
    true
    ;;
  setshare)
    IFS= read -r m
    IFS= read -r d
    if [ "$m" = off ]; then
      ask /bin/bash "$R/root.sh" share-off
      echo ok; exit 0
    fi
    u="$(nic)"
    case "$d" in en[0-9]*) ;; *) stop "Choose a wired port first." ;; esac
    [ -n "$u" ] && [ "$u" != "$d" ] || stop "Wi-Fi must be connected first."
    on || stop "Wi-Fi must be connected first."
    v="$(svc "$u")"
    x="$("$NS" -getdnsservers "$v" 2>/dev/null | grep -E '^[0-9.]+$')"
    [ -n "$x" ] || x="$(scutil --dns 2>/dev/null | awk '/^resolver #1$/{f=1;next}/^resolver #2/{exit}f&&/nameserver/&&$3~/^[0-9.]+$/{print $3}')"
    ask /bin/bash "$R/root.sh" share-on "$u" "$d" $x
    echo ok
    ;;
  speed)
    o="$(networkQuality -s 2>&1 | tr '\r' '\n')"
    g() { printf '%s\n' "$o" | sed -n "s/^.*$1: *//p" | tail -1; }
    d="$(printf '%s\n' "$o" | sed -nE 's/^(Downlink|Download) capacity: *//p' | tail -1)"
    u="$(printf '%s\n' "$o" | sed -nE 's/^(Uplink|Upload) capacity: *//p' | tail -1)"
    [ -n "$d" ] || stop "The speed test did not finish. Check that the internet works."
    printf 'down\t%s\nup\t%s\nidle\t%s\nresp\t%s\n' "$d" "$u" "$(g 'Idle Latency' | sed 's/ |.*//;s/milliseconds/ms/')" "$(printf '%s\n' "$o" | sed -nE 's/^(Downlink )?Responsiveness: *([A-Za-z]+).*/\2/p' | tail -1)"
    ;;
  reset)
    remember
    : >"$PAUSE"
    on && "$C" disconnect >/dev/null 2>&1
    "$C" power off >/dev/null 2>&1
    sleep "${GAP:-2}"
    resume
    "$C" power on >/dev/null 2>&1 || stop "The Wi-Fi card did not come back. Restart the HP."
    rejoin
    echo ok
    ;;
  check) # find where the connection breaks
    l() { printf '%s\t%s\t%s\n' "$1" "$2" "$3"; }
    "$C" status >/dev/null 2>&1 && l ok "Wi-Fi driver" "Running" || {
      l bad "Wi-Fi driver" "Not answering. Restart the HP from its normal macOS entry."; exit 0
    }
    "$C" status 2>/dev/null | grep -q '^Power: *on' && l ok "Wi-Fi" "On" || {
      l bad "Wi-Fi" "Turned off"; exit 0
    }
    me="$(cur)"
    [ -n "$me" ] && l ok "Network" "Connected to $me" || {
      l bad "Network" "Not connected"; exit 0
    }
    n="$(nic)"
    ip="$(ipconfig getifaddr "$n" 2>/dev/null)"
    [ -n "$ip" ] && l ok "IP address" "$ip" || {
      l bad "IP address" "The router has not given this Mac an address. Try Renew."; exit 0
    }
    gw="$(networksetup -getinfo "$(svc "$n")" 2>/dev/null | sed -n 's/^Router: *//p' | head -1)"
    if [ -n "$gw" ] && ping -c 3 -t 4 "$gw" >/dev/null 2>&1; then l ok "Router" "$gw answers"; else l bad "Router" "${gw:-No router} does not answer"; fi
    if ping -c 3 -t 5 1.1.1.1 >/dev/null 2>&1; then l ok "Internet" "Reachable"; else l bad "Internet" "Not reachable"; fi
    dscacheutil -q host -a name apple.com 2>/dev/null | grep -q ip_address && l ok "DNS" "Website names work" || l bad "DNS" "Website names don't work. Try 1.1.1.1 as the DNS server."
    ;;
  login)
    IFS= read -r v
    if [ "$v" = on ]; then loginfile "$LN"; else for f in "$LA" "$LX"; do [ -f "$f" ] && mv "$f" "$DIR/login-off.plist"; done; fi
    echo ok
    ;;
  claim)
    for f in "$LX" "$LD"/local.hp.wifiapp.plist "$LD"/local.hp.wifiapp11.plist "$LD"/local.hp.btapp.plist "$LD"/local.hp.btapp11.plist; do [ -f "$f" ] && {
      loginfile "$LN"; break
    }; done
    true
    ;; # opening this look takes over "open at login" from the other one
  prefs)
    for f in asknew legacy authjoin authpower; do printf '%s\t%s\n' "$f" "$(pref $f && echo on || echo off)"; done
    printf 'reconnect\t%s\n' "$(pref noreconnect && echo off || echo on)"
    ;;
  setpref)
    IFS= read -r f
    IFS= read -r v
    case "$f" in asknew | legacy) ;; reconnect)
      [ "$v" = on ] && rm -f "$DIR/pref-noreconnect" || : >"$DIR/pref-noreconnect"
      echo ok; exit 0
      ;;
    authjoin | authpower) ask /usr/bin/true ;; *) stop "unknown" ;; esac
    if [ "$v" = on ]; then : >"$DIR/pref-$f"; else rm -f "$DIR/pref-$f"; fi
    rm -f "$DIR/asked"
    echo ok
    ;;
  import)
    oldnets || {
      echo ok; exit 0
    }
    t="$(osascript -e 'do shell script "cat /usr/local/etc/hp-wifi 2>/dev/null; launchctl bootout system/local.hp.wifi 2>/dev/null; mv /Library/LaunchDaemons/local.hp.wifi.plist /usr/local/etc/ && rm -f /usr/local/etc/hp-wifi /usr/local/etc/hp-wifi-names" with prompt "TRCC will take over your saved networks from HP Setup." with administrator privileges without altering line endings' 2>&1)" || stop "The saved networks were not moved."
    printf '%s\n' "$t" | while IFS= read -r a && IFS= read -r b; do [ -n "$a" ] && { known "$a" || keep "$a" "$b"; }; done
    echo ok
    ;;
  watch) # every 20 seconds: count traffic, and rejoin a saved network if the connection dropped. Exit 3 = something changed
    tally
    [ -f "$PAUSE" ] && exit 0
    oldnets && exit 0
    on && {
      remember
      rm -f "$DIR/asked"; exit 0
    }
    [ -s "$NAMES" ] || pref asknew || exit 0
    touch "$NAMES"
    seen="$(scan)"
    near="$(printf '%s\n' "$seen" | rows | cut -f4-)"
    is() { printf '%s\n' "$near" | grep -qxF -- "$1"; }
    while IFS= read -r s <&3; do has noauto "$s" || { is "$s" && join "$s" "$(pw "$s")" && exit 3; }; done 3<"$NAMES"
    while IFS= read -r s <&3; do has noauto "$s" || has nohidden "$s" || is "$s" || { join "$s" "$(pw "$s")" && exit 3; }; done 3<"$NAMES"
    # nothing known in range: offer the others once
    pref asknew && [ ! -f "$DIR/asked" ] && [ -n "$(printf '%s\n' "$seen" | rows | older)" ] && {
      : >"$DIR/asked"; exit 4
    }
    exit 0
    ;;
  *) stop "unknown" ;;
esac
