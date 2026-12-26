#!/bin/bash
# TRCC @VERSION@: one popup with separate windows for Wi-Fi, Bluetooth, sound with equaliser, and display. Once it is running, the other HP WiFi, HP Bluetooth and TRCC 11 apps go to the Trash.
AP="${APPS:-/Applications}"
M="$AP/TRCC.app"
B="$AP/HP Connect.app" # its name until version 3.5
LA="$HOME/Library/LaunchAgents"
O="$HOME/Library/Application Support/HP Connect/previous-1.1"
LSR=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister
stop() {
  echo "STOPPED: $*"; exit 1
}
quit() {
  for a in "HP WiFi" "HP WiFi 11" "HP Bluetooth" "HP Bluetooth 11" "HP Connect 11" "HP Connect" TRCC; do pkill -x "$a"; done
  sleep "${GAP:-1}"
}
[ "$(id -u)" != 0 ] || [ -n "$TESTROOT" ] || stop "run it without sudo."
[ ! -e "$M" ] || grep -q local.hp.connect "$M/Contents/Info.plist" 2>/dev/null || stop "there is already a different app called TRCC."
K=""
for a in TRCC "HP Connect" "HP WiFi" "HP WiFi 11" "HP Connect 11"; do
  f="$AP/$a.app/Contents/Resources/rtw88ctl"
  [ -z "$K" ] && [ -f "$f" ] && K="$f"
done
# First install: rtw88ctl from the Feixiao download works too.
for f in "${CTL:-/usr/local/bin/rtw88ctl}" "$HOME"/Downloads/rtw88ctl "$HOME"/Downloads/*/rtw88ctl; do
  [ -z "$K" ] && [ -f "$f" ] && K="$f"
done
[ -n "$K" ] || stop "the Wi-Fi driver tool (rtw88ctl) was not found, so nothing was changed. Download Feixiao from github.com/JoMei9019-real/Feixiao/releases, unzip it in Downloads, then run this again."
T="$(mktemp -d)" || stop "no temp folder"
E="$T/log"
{
  echo "TRCC @VERSION@ $(date)"
  sw_vers
} >"$E" 2>&1
D=-D
printf 'YQ==' | base64 -D >/dev/null 2>&1 || D=-d
cp "$K" "$T/drv" || stop "could not copy the Wi-Fi driver tool."
un() { base64 $D | gunzip >"$T/$1"; }
ck() { [ "$(shasum -a 256 "$T/$1" | cut -d' ' -f1)" = "$2" ] || stop "the download is damaged. Download it again."; }
@PAYLOAD@
back() {
  quit
  rm -rf "$M"
  if [ -d "$O/TRCC.app" ]; then
    cp -R "$O/TRCC.app" "$AP/"
    open "$M"
    echo "The version you had before is back. No apps were removed."
  elif [ -d "$B" ]; then
    open "$B"
    echo "HP Connect is still there and open again. No apps were removed."
  fi
}
plain() { mkdir -p "$M/Contents/MacOS" "$R" && cp "$T/mac" "$M/Contents/MacOS/TRCC" && cp "$T/bt" "$R/hpbt" && cp "$T/net" "$R/hpnet" && cp "$T/drv" "$R/rtw88ctl" && cp "$T/sys" "$R/hpsys" && cp "$T/media" "$R/hpmedia.dylib" && chmod 755 "$R/hpsys" "$M/Contents/MacOS/TRCC" "$R/hpbt" "$R/hpnet" "$R/rtw88ctl"; }
sign() {
  for x in hpbt hpnet hpsys hpmedia.dylib rtw88ctl; do codesign --verify "$R/$x" 2>/dev/null || codesign --force --sign - "$R/$x" >>"$E" 2>&1; done
  codesign --force --sign - "$M" >>"$E" 2>&1 && codesign --verify --strict "$M" >>"$E" 2>&1 || unsign
}
unsign() {
  echo "using it unsigned" >>"$E"
  [ -d "$M/Contents/_CodeSignature" ] && mv "$M/Contents/_CodeSignature" "$T/sig"
  plain
}
quit
rm -rf "$O"
mkdir -p "$O"
if [ -d "$M" ]; then
  mkdir -p "$O" && cp -R "$M" "$O/" || stop "could not save the version you have now."
  rm -rf "$M"
fi
R="$M/Contents/Resources"
plain && cp "$T/ui" "$R/ui.html" && cp "$T/set" "$R/settings.html" && cp "$T/engine" "$R/engine.sh" && cp "$T/root" "$R/root.sh" && cp "$T/bteng" "$R/btengine.sh" && cp "$T/syeng" "$R/syengine.sh" && cp "$T/btroot" "$R/btroot.sh" && cp "$T/icon" "$R/AppIcon.icns" && chmod 755 "$R"/*.sh && cat >"$M/Contents/Info.plist" <<'P' || {
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleName</key><string>TRCC</string><key>CFBundleDisplayName</key><string>TRCC</string><key>CFBundleGetInfoString</key><string>Top Right Corner Corrector</string>
<key>CFBundleIdentifier</key><string>local.hp.connect</string><key>CFBundleExecutable</key><string>TRCC</string>
<key>CFBundleIconFile</key><string>AppIcon</string><key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleVersion</key><string>@BUILD@</string><key>CFBundleShortVersionString</key><string>@VERSION@</string>
<key>LSMinimumSystemVersion</key><string>11.0</string><key>NSHighResolutionCapable</key><true/><key>LSUIElement</key><true/>
<key>NSBluetoothAlwaysUsageDescription</key><string>TRCC finds, pairs and connects your Bluetooth devices.</string>
<key>NSAudioCaptureUsageDescription</key><string>TRCC passes your sound through its equaliser and boost. Nothing is recorded or saved.</string>
</dict></plist>
P
  back
  stop "could not install."
}
sign
touch "$M"
"$LSR" -f "$M" 2>/dev/null
up() {
  echo "== open" >>"$E"
  open "$M" >>"$E" 2>&1
  echo "open said $?" >>"$E"
  i=0
  while ! pgrep -x "TRCC" >/dev/null; do
    i=$((i + 1))
    [ $i -ge "${TRIES:-30}" ] && {
      echo "it never appeared" >>"$E"; return 1
    }
    sleep "${GAP:-1}"
  done
  echo "appeared after $i s" >>"$E"
  sleep "${WAIT:-8}"
  pgrep -x "TRCC" >/dev/null && return 0
  echo "it closed by itself" >>"$E"; return 1
}
echo "Checking TRCC... Click Allow if macOS asks about Bluetooth. This can take a minute."
if ! up; then
  ok=""
  if [ -d "$M/Contents/_CodeSignature" ]; then
    echo "Trying another way..."
    quit
    unsign
    "$LSR" -f "$M" 2>/dev/null
    up && ok=1
  fi
  if [ -z "$ok" ]; then
    echo "Finding out why. This can take a minute..."
    quit
    {
      echo "== crash reports"
      find "$HOME/Library/Logs/DiagnosticReports" \( -name 'TRCC*' -o -name 'hpbt*' -o -name 'hpsys*' \) -mmin -15 2>/dev/null | head -3 | while IFS= read -r f; do
        echo "-- $f"
        head -c 6000 "$f"
        echo
      done
      echo "== system log"
      log show --last 4m --style compact --predicate 'process == "TRCC" OR process == "hpbt" OR process == "hpsys" OR eventMessage CONTAINS "TRCC" OR eventMessage CONTAINS "local.hp.connect"' 2>&1 | cut -c1-400 | tail -150
    } >>"$E" 2>&1
    cp "$E" "$HOME/Desktop/trcc-error.txt"
    back
    stop "TRCC @VERSION@ would not start. Send me trcc-error.txt from your Desktop."
  fi
fi
# TRCC is running, so the others can go
left=""
mkdir -p "$HOME/.Trash" 2>/dev/null
for p in "HP WiFi:local.hp.wifiapp" "HP WiFi 11:local.hp.wifiapp11" "HP Bluetooth:local.hp.btapp" "HP Bluetooth 11:local.hp.btapp11" "HP Connect 11:local.hp.connect11" "HP Connect:local.hp.connect"; do
  a="${p%%:*}"
  b="${p#*:}"
  x="$AP/$a.app"
  [ -d "$x" ] || continue
  grep -q "<string>$b</string>" "$x/Contents/Info.plist" 2>/dev/null || {
    left="$left $a,"; continue
  } # not one of ours
  "$LSR" -u "$x" 2>/dev/null
  mv "$x" "$HOME/.Trash/$a $(date +%H%M%S).app" 2>/dev/null && echo "Moved to the Trash: $a" || left="$left $a,"
done
for f in wifiapp wifiapp11 btapp btapp11 connect11; do [ -f "$LA/local.hp.$f.plist" ] && mv "$LA/local.hp.$f.plist" "$O/"; done
G="$AP/Fix WiFi.app/Contents/Resources/go.sh"
# the Wi-Fi link app and "open at login" follow the new name
if [ -f "$G" ]; then sed -e 's|/Applications/HP WiFi\.app|/Applications/TRCC.app|' -e 's|pgrep "HP WiFi"|pgrep "TRCC"|' -e 's/HP (WiFi|Connect)/(HP WiFi|TRCC)/' -e 's/HP Connect/TRCC/g' "$G" >"$T/go" && bash -n "$T/go" && cp "$T/go" "$G" && codesign --force --sign - "$AP/Fix WiFi.app" 2>/dev/null; fi
L="$LA/local.hp.connect.plist"
if [ -f "$L" ] && grep -q "HP Connect.app" "$L"; then sed 's|HP Connect\.app/Contents/MacOS/HP Connect|TRCC.app/Contents/MacOS/TRCC|' "$L" >"$T/login" && cp "$T/login" "$L"; fi
rm -rf "${T:?}"
[ -z "$left" ] || echo "Could not move:$left drag them to the Trash yourself."
echo "Done. Top Right Corner Corrector (TRCC) is installed, and it is open."
