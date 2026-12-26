#!/bin/bash
# TRCC: sound, equaliser, display and media. Runs as the normal user; nothing here opens System Settings.
export PATH="${TESTPATH:-}/usr/bin:/bin:/usr/sbin:/sbin" LC_ALL="${TESTLC:-en_US.UTF-8}"
R="$(cd "$(dirname "$0")" && pwd)"
H="$R/hpsys"
DIR="$HOME/Library/Application Support/HP WiFi"
mkdir -p "$DIR"
Q="$DIR/eq"
P="$DIR/eq-presets"
stop() {
  echo "$*"; exit 1
}
num() { case "$1" in '' | *[!0-9.-]*) stop "That value isn't a number." ;; esac; }
media() { /usr/bin/perl -e 'use DynaLoader; my $h=DynaLoader::dl_load_file($ARGV[0],0) or exit 1; my $s=DynaLoader::dl_find_symbol($h,$ARGV[1]) or exit 1; DynaLoader::dl_install_xsub("main::f",$s); &{"main::f"}();' "$R/hpmedia.dylib" "$1" 2>/dev/null; }
IFS= read -r a
IFS= read -r b
case "$1" in
  audio)
    "$H" audio || stop "macOS can't see a sound card."
    pgrep -x eqMac >/dev/null && echo "eqmac	on"
    printf 'eqstate\t%s\n' "$(head -1 "$Q.state" 2>/dev/null)"
    ;;
  vol | invol | bal)
    num "$a"
    "$H" "$1" "$a" || stop "This device has no volume control."
    echo ok
    ;;
  mute)
    "$H" mute "$a" || stop "This device can't be muted."
    echo ok
    ;;
  out | in)
    num "$a"
    "$H" "$1" "$a" || stop "macOS couldn't switch to that device."
    echo ok
    ;;
  eqget)
    cat "$Q" 2>/dev/null
    echo "--"
    cat "$P" 2>/dev/null
    true
    ;;
  eqset) {
    [ -n "$a" ] && printf '%s\n' "$a"
    [ -n "$b" ] && printf '%s\n' "$b"
    cat
  } >"$Q.new" && mv "$Q.new" "$Q" && echo ok ;;
  presets) {
    [ -n "$a" ] && printf '%s\n' "$a"
    [ -n "$b" ] && printf '%s\n' "$b"
    cat
  } >"$P.new" && mv "$P.new" "$P" && echo ok ;;
  quiteqmac)
    osascript -e 'quit app "eqMac"' >/dev/null 2>&1
    for i in 1 2 3 4 5 6; do
      pgrep -x eqMac >/dev/null || {
        echo ok; exit 0
      }
      sleep "${GAP:-0.5}"
    done
    stop "eqMac is still open. Quit it from its own window."
    ;;
  allow)
    tccutil reset AudioCapture local.hp.connect >/dev/null 2>&1
    pkill -f "$H eq" 2>/dev/null
    sleep "${GAP:-4}"
    echo ok
    ;;
  eqrestart)
    pkill -f "$H eq" 2>/dev/null
    sleep "${GAP:-4}"
    echo ok
    ;;
  disp) "$H" disp ;;
  bright)
    num "$a"
    "$H" bright "$a" || stop "macOS can't change this screen's brightness."
    echo ok
    ;;
  dark)
    "$H" dark "$a" || stop "macOS couldn't change the appearance."
    echo ok
    ;;
  night)
    if [ -n "$b" ]; then
      num "$b"
      "$H" night "$a" "$b"
    else "$H" night "$a"; fi || stop "Night Shift isn't available on this screen."
    echo ok
    ;;
  mode)
    case "$a" in *[!0-9x]* | '') stop unknown ;; esac
    "$H" mode "$a" || stop "macOS couldn't use that resolution."
    echo ok
    ;;
  media) media hp_get ;;
  art) media hp_art ;;
  toggle | next | prev)
    media "hp_$1"
    echo ok
    ;;
  *) stop unknown ;;
esac
