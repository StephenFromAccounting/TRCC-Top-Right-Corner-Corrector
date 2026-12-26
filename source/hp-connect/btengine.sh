#!/bin/bash
# TRCC, the Bluetooth half. Runs as the normal user.
export PATH="${TESTPATH:-}/usr/bin:/bin:/usr/sbin:/sbin" LC_ALL="${TESTLC:-en_US.UTF-8}"
R="$(cd "$(dirname "$0")" && pwd)"
C="$R/hpbt"
APP="$(cd "$R/../.." && pwd)"
EXE="$(basename "$APP" .app)"
DIR="$HOME/Library/Application Support/HP Bluetooth"
mkdir -p "$DIR"
LD="$HOME/Library/LaunchAgents"
case "$EXE" in *11) LN=local.hp.connect11 ;; *) LN=local.hp.connect ;; esac
stop() {
  echo "$*"; exit 1
}
addr() { case "$1" in '' | *[!A-Fa-f0-9:-]*) stop "That device was not found." ;; esac; }
run() {
  o="$("$C" "$@" 2>/dev/null)"
  r=$?
  [ $r -lt 128 ] || stop "macOS isn't letting this app use Bluetooth. Click Ask Again under Bluetooth options."
  [ $r = 0 ] || stop "${o:-Bluetooth did not answer. Try Repair Bluetooth.}"
}
admin() { osascript -e 'on run a' -e 'set c to ""' -e 'repeat with x in a' -e 'set c to c & quoted form of x & " "' -e 'end repeat' -e 'do shell script c with prompt "TRCC wants to change your Bluetooth settings." with administrator privileges' -e 'end run' "$@" 2>&1 >/dev/null; }
ask() { e="$(admin /bin/bash "$R/btroot.sh" "$@")" || case "$e" in *-128* | "") stop "Nothing was changed." ;; *) stop "$(printf '%s\n' "$e" | sed -e 's/^.*execution error: //' -e 's/ (-*[0-9]*)$//' | head -1)" ;; esac; }
# which devices were connected last, so turning Bluetooth back on brings them back
remember() {
  l="$("$C" list 2>/dev/null | awk -F '\t' '$3=="on"{print $2}')"
  [ -n "$l" ] && printf '%s\n' "$l" >"$DIR/last"
  true
}
rejoin() {
  [ -f "$DIR/noreconnect" ] && return 0
  [ -s "$DIR/last" ] || return 0
  for t in 1 2; do
    sleep "${GAP:-2}"
    left=0
    while IFS= read -r a <&3; do
      case "$a" in '' | *[!A-Fa-f0-9:-]*) continue ;; esac
      [ "$("$C" state 2>/dev/null | sed -n 1p)" = on ] || return 0
      "$C" list 2>/dev/null | awk -F '\t' -v a="$a" '$2==a&&$3=="on"{f=1}END{exit !f}' || "$C" connect "$a" >/dev/null 2>&1 || left=1
    done 3<"$DIR/last"
    [ $left = 0 ] && return 0
  done
  true
}
case "$1" in
  status)
    s="$("$C" state 2>/dev/null)"
    r=$?
    [ $r -lt 128 ] || {
      echo denied; exit 0
    }
    p="$(printf '%s\n' "$s" | sed -n 1p)"
    [ "$p" = on ] && {
      remember
      n="$("$C" list 2>/dev/null | awk -F '\t' '$3=="on"{n++}END{print n+0}')"
    }
    printf '%s\n%s\n%s\n%s\n' "${p:-none}" "${n:-0}" "$(printf '%s\n' "$s" | sed -n 2p)" ""
    ;;
  list)
    o="$("$C" list 2>/dev/null)"
    [ $? -lt 128 ] || {
      echo denied; exit 0
    }
    printf '%s\n' "$o"
    ;;
  profile) system_profiler SPBluetoothDataType -json 2>/dev/null ;;
  on)
    run power on
    echo ok
    ;;
  off)
    remember
    run power off
    echo ok
    ;;
  reconnect)
    rejoin
    echo ok
    ;;
  autoconnect)
    IFS= read -r v
    [ "$v" = on ] && rm -f "$DIR/noreconnect" || : >"$DIR/noreconnect"
    echo ok
    ;;
  disc)
    IFS= read -r v
    case "$v" in on | off) ;; *) stop unknown ;; esac
    run disc "$v"
    echo ok
    ;;
  connect | disconnect | forget)
    IFS= read -r a
    addr "$a"
    run "$1" "$a"
    [ "$1" = connect ] && remember
    [ "$1" = forget ] && [ -f "$DIR/last" ] && {
      grep -vxF -- "$a" "$DIR/last" >"$DIR/last.new"
      mv "$DIR/last.new" "$DIR/last"
    }
    echo ok
    ;;
  sound)
    IFS= read -r a
    addr "$a"
    run sound "$a"
    echo "$o"
    ;;
  usesound)
    IFS= read -r a
    addr "$a"
    run sound "$a" set
    echo ok
    ;;
  send) # pick a file, then macOS's own Bluetooth File Exchange sends it
    f="$(osascript -e 'tell me to activate' -e 'POSIX path of (choose file with prompt "Choose a file to send by Bluetooth:")' 2>/dev/null)" || {
      echo ok; exit 0
    }
    open -a "Bluetooth File Exchange" "$f" 2>/dev/null || stop "Bluetooth File Exchange did not open."
    echo ok
    ;;
  opts)
    printf 'auto\t%s\n' "$([ -f "$DIR/noreconnect" ] && echo off || echo on)"
    printf 'receive\t%s\n' "$([ "$(defaults -currentHost read com.apple.Bluetooth PrefKeyServicesEnabled 2>/dev/null)" = 1 ] && echo on || echo off)"
    printf 'name\t%s\n' "$(scutil --get ComputerName 2>/dev/null)"
    printf 'startup\t%s\n' "$([ -f "${PFX:-}/Library/LaunchDaemons/local.hp-bt-fix.plist" ] && echo on || echo off)"
    printf 'log\t%s\n' "$(tail -1 "${PFX:-}/var/log/hp-bt-fix.log" 2>/dev/null)"
    ;;
  receive)
    IFS= read -r v
    [ "$v" = on ] && b=true || b=false
    defaults -currentHost write com.apple.Bluetooth PrefKeyServicesEnabled -bool $b || stop "Nothing was changed."
    echo ok
    ;;
  rename)
    IFS= read -r v
    [ -n "$v" ] || stop "Type a name."
    ask name "$v"
    echo ok
    ;;
  fix)
    remember
    ask fix
    sleep "${GAP:-12}"
    "$C" power on >/dev/null 2>&1
    rejoin
    echo ok
    ;;
  startup)
    IFS= read -r v
    case "$v" in on | off) ;; *) stop unknown ;; esac
    ask "startup-$v"
    echo ok
    ;;
  allow)
    tccutil reset BluetoothAlways "$LN" >/dev/null 2>&1
    "$C" list >/dev/null 2>&1
    [ $? -lt 128 ] || stop "Click Allow when macOS asks about Bluetooth, then try again."
    echo ok
    ;;
  watch) exit 0 ;;
  *) stop unknown ;;
esac
