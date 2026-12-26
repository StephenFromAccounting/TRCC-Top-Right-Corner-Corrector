<img src="images/trcc-icon.png" width="96" align="right">

# TRCC: Top Right Corner Corrector

**Fixes the top right corner of a Hackintosh.** On a Realtek Hackintosh, Apple's Wi-Fi menu can't see the card. TRCC replaces it, and puts Wi-Fi, Bluetooth, sound, an equaliser, display and hidden icons in one popup that looks like the Mac's own.

Made for my [HP Pavilion 24-r031a Hackintosh](https://github.com/StephenFromAccounting/HP-Pavilion-24-r031a-Hackintosh) with a Realtek RTL8822BE.

**On my menu bar:** the arrow, Wi-Fi, sound and the Show Desktop strip at the far right are TRCC. The Control Centre icon opens its popup.

![TRCC in my menu bar](images/menu-bar.png)

<p>
<img src="images/trcc.jpg" width="332" alt="The TRCC popup with Wi-Fi, Bluetooth, sound and display">
<img src="images/trcc-wifi.jpg" width="320" alt="The Wi-Fi window">
</p>

## Install

**1. The Wi-Fi driver.** Your Mac needs [Feixiao](https://github.com/JoMei9019-real/Feixiao/releases) loaded by OpenCore. Unzip its download in **Downloads**, because TRCC uses the `rtw88ctl` tool inside.

**2. TRCC.** Paste this into **Terminal**:

```bash
curl -fsSL https://raw.githubusercontent.com/StephenFromAccounting/TRCC-Top-Right-Corner-Corrector/main/trcc.sh -o /tmp/trcc.sh && bash /tmp/trcc.sh
```

Not online yet? Download `trcc.sh` on another computer, carry it over on a USB, and run `bash` followed by the file.

Needs an **Intel** Mac or Hackintosh on **macOS 11 or newer**. The equaliser needs **14.2 or newer**.

## What it does

| | |
|---|---|
| **Wi-Fi** | Turn it on or off, join, forget, reconnect at startup, DNS, proxies, internet sharing, speed test |
| **Bluetooth** | Pair, connect, rename and forget devices |
| **Sound** | Output, input, balance and a 10-band equaliser with presets |
| **Display** | Brightness, resolution, Night Shift, Dark Mode |
| **VPN** | Add and connect without opening System Settings |
| **Hidden icons** | A circle in the menu bar that tucks other icons away. Hold ⌘ and drag icons past it |
| **Show Desktop** | A strip at the far right, like Windows |

Click an icon in the popup to switch it on or off. Click its name or arrow to open its window.

## Know before you install

- Your Wi-Fi password is visible to other programs on the Mac for a moment while it joins.
- The DNS boxes take IPv4 addresses only.
- Apple's Control Centre icon and the clock can't be moved.
- Bluetooth also needs its own [driver set-up](https://github.com/StephenFromAccounting/HP-Pavilion-24-r031a-Hackintosh/blob/main/SETUP.md#9-bluetooth).

## If something goes wrong

If it won't start, it leaves `trcc-error.txt` on your Desktop and puts the version you had before back. Open an issue and attach that file.

## Build it yourself

```bash
cd source
pip install ziglang
python3 build.py
```

The installer lands in `source/out`. `hpbt`, `hpnet` and `hpmedia.dylib` come ready built, with their code beside them.

## Also by me

**[HP Files](https://github.com/StephenFromAccounting/HP-Files)**, the file manager that goes with it · **[The full Hackintosh setup](https://github.com/StephenFromAccounting/HP-Pavilion-24-r031a-Hackintosh)**

## Licence

[MIT](LICENSE). Parts follow blueutil, macosvpn and mediaremote-adapter ([notices](THIRD-PARTY.md)). Feixiao isn't included, and has its own licence. Not made or endorsed by HP, Apple or Realtek. Made with Claude.
