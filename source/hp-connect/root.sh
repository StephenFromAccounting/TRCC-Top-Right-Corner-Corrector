#!/bin/bash
# Steps that need the Mac password, run once per prompt.
export PATH="${TESTPATH:-}/usr/bin:/bin:/usr/sbin:/sbin"
ST="${SHARESTATE:-/var/run/hpwifi.share}"
BP="${BOOTPLIST:-/etc/bootpd.plist}"
AN=com.apple/hpwifi
H="$(cd "$(dirname "$0")" && pwd)"
fail() {
  /bin/bash "$0" share-off
  echo "Sharing could not start." >&2; exit 1
}
case "$1" in
  share-off)
    [ -f "$ST" ] || exit 0
    {
      read -r up dn
      read -r tok
    } <"$ST"
    mine=""
    grep -q "HP WiFi" "$BP" 2>/dev/null && mine=1
    pfctl -a $AN -F all 2>/dev/null
    [ -n "$tok" ] && pfctl -X "$tok" 2>/dev/null
    launchctl unload /System/Library/LaunchDaemons/bootps.plist 2>/dev/null
    sysctl -w net.inet.ip.forwarding=0 >/dev/null
    ipconfig set "$dn" DHCP
    if [ -f "$BP.before-hpwifi" ]; then mv "$BP.before-hpwifi" "$BP"; elif [ -n "$mine" ]; then rm -f "$BP"; fi
    rm -f "$ST"
    ;;
  share-on)
    up="$2"
    dn="$3"; shift 3
    case "$up$dn" in *[!a-z0-9]*) exit 1 ;; esac
    [ -f "$ST" ] && /bin/bash "$0" share-off
    printf '%s %s\n\n' "$up" "$dn" >"$ST"
    chmod 644 "$ST"
    ipconfig set "$dn" MANUAL 192.168.137.1 255.255.255.0 || fail
    [ -f "$BP" ] && ! grep -q 'HP WiFi' "$BP" && cp "$BP" "$BP.before-hpwifi"
    {
      echo '<?xml version="1.0" encoding="UTF-8"?><!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd"><plist version="1.0"><dict><key>bootp_enabled</key><false/>'
      echo "<key>dhcp_enabled</key><array><string>$dn</string></array><key>Subnets</key><array><dict><key>name</key><string>HP WiFi</string><key>net_address</key><string>192.168.137.0</string><key>net_mask</key><string>255.255.255.0</string>"
      echo '<key>net_range</key><array><string>192.168.137.2</string><string>192.168.137.200</string></array><key>allocate</key><true/><key>dhcp_router</key><string>192.168.137.1</string><key>dhcp_domain_name_server</key><array>'
      [ $# -gt 0 ] || set -- 1.1.1.1
      for d in "$@"; do echo "<string>$d</string>"; done
      echo '</array></dict></array></dict></plist>'
    } >"$BP"
    sysctl -w net.inet.ip.forwarding=1 >/dev/null || fail
    printf 'nat on %s inet from 192.168.137.0/24 to any -> (%s)\npass in quick on %s inet from 192.168.137.0/24 to any keep state\npass out quick on %s inet from 192.168.137.0/24 to any keep state\n' "$up" "$up" "$dn" "$up" | pfctl -a $AN -f - 2>/dev/null || fail
    tok="$(pfctl -E 2>&1 | sed -n 's/^Token *: *//p')"
    printf '%s %s\n%s\n' "$up" "$dn" "$tok" >"$ST"
    launchctl unload /System/Library/LaunchDaemons/bootps.plist 2>/dev/null
    launchctl load -F /System/Library/LaunchDaemons/bootps.plist || fail
    ;;
  vpn-del)
    case "$3" in '' | *[!A-Fa-f0-9-]*) exit 1 ;; esac
    networksetup -removenetworkservice "$2" || exit 1
    for x in "" .SS .XAUTH; do security delete-generic-password -s "$3$x" /Library/Keychains/System.keychain; done >/dev/null 2>&1; exit 0
    ;;
  vpn-add) "$H/hpnet" add "$2" >&2 ;;
  *) exit 1 ;;
esac
