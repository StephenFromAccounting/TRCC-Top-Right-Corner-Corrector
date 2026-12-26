#!/bin/bash
# TRCC: Bluetooth steps that need the Mac password.
export PATH="${TESTPATH:-}/usr/bin:/bin:/usr/sbin:/sbin"
F="${PFX:-}/usr/local/bin/hp-bt-fix"
P="${PFX:-}/Library/LaunchDaemons/local.hp-bt-fix.plist"
case "$1" in
  fix)
    nvram bluetoothExternalDongleFailed=%00
    pkill bluetoothd; exit 0
    ;;
  name)
    scutil --set ComputerName "$2" && pkill bluetoothd; exit 0
    ;;
  startup-off)
    launchctl bootout system/local.hp-bt-fix 2>/dev/null
    rm -f "$F" "$P"
    ;;
  startup-on)
    mkdir -p "$(dirname "$F")" "$(dirname "$P")"
    cat >"$F" <<'X'
#!/bin/bash
# HP Bluetooth: wait for the chip's firmware, then make macOS retry it.
export PATH=/usr/bin:/bin:/usr/sbin:/sbin
say(){ echo "$(date '+%F %T') $*"; }
ok(){ system_profiler SPBluetoothDataType 2>/dev/null | grep -q THIRD_PARTY_DONGLE; }
[ "$(id -u)" = 0 ] || { echo "Run it with sudo"; exit 1; }
for i in $(seq 1 45); do ioreg -l -w0 | grep -q '"RealtekFirmwareLoaded" = Yes' && break; sleep 2; done
for try in 1 2 3 4; do
  if ok; then say "Bluetooth OK (check $try)"; exit 0; fi
  say "Not ready, retry $try"; nvram bluetoothExternalDongleFailed=%00; pkill bluetoothd; sleep 20
done
if ok; then say "Bluetooth OK"; else say "Still not working"; exit 1; fi
X
    cat >"$P" <<'X'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>Label</key><string>local.hp-bt-fix</string>
<key>ProgramArguments</key><array><string>/usr/local/bin/hp-bt-fix</string></array>
<key>RunAtLoad</key><true/>
<key>StandardOutPath</key><string>/var/log/hp-bt-fix.log</string>
<key>StandardErrorPath</key><string>/var/log/hp-bt-fix.log</string>
</dict></plist>
X
    chown root:wheel "$F" "$P"
    chmod 755 "$F"
    chmod 644 "$P"
    launchctl bootout system/local.hp-bt-fix 2>/dev/null
    launchctl bootstrap system "$P"
    ;;
  *) exit 1 ;;
esac
