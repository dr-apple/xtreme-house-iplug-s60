# xtreme house iPlug S60

**English** · [Deutsch](README.de.md)

![xtreme house](brand/logo.png)

Custom firmware for the Sonoff S60 smart plug (ESP32-C3): switching, power metering, energy counters and an optional Bluetooth proxy for Home Assistant.
Web interface, update and backup come from [xtreme-house-core](https://github.com/dr-apple/xtreme-house-core) and look the same on every xtreme house module.

> **Status 0.1.2.** Runs on four S60, three of them converted over Wi-Fi directly from ESPHome. Tested in depth on one S60: relay, button, metering with loads up to about 2 kW, counters, countdown, Wi-Fi update, Bluetooth proxy and Home Assistant. The readings have not been compared with a calibrated meter. The first installation from ESPHome has not been tested again with this version. If it fails, the only way back is opening the plug and flashing it over serial. Back up the flash first.

## Features

- **Relay** with configurable behaviour after a power failure. Restarts and updates keep the output on without interruption
- **Metering** of power, current, voltage, apparent and reactive power and power factor, using the factory calibration
- **Energy** today, week, month, year and total
- **Button** with single or multi press (single, double, triple, long). Switches directly in the device, even without Wi-Fi, or only reports to Home Assistant
- **Bluetooth proxy** for Home Assistant, can be switched on and off in the settings
- **Overload protection** with adjustable limit and a **countdown**
- MQTT discovery, the room is passed on as area
- Web interface in German and English, light and dark, optionally with password
- Reachable in the network by its device name, e.g. `http://kitchen-light.local`, without a name at `http://xhs60-<id>.local` (from 0.1.2)
- Settings backup with encrypted credentials

## Web interface

| Control | Status | Settings |
|---|---|---|
| ![Control](docs/images/web-steuerung.jpg) | ![Status](docs/images/web-status.jpg) | ![Settings](docs/images/web-einstellungen.jpg) |

## Installation

The firmware is installed over Wi-Fi on an S60 that already runs **ESPHome**. [firmware-liberator](https://github.com/adamsthws/firmware-liberator) describes how to get ESPHome onto the device.

1. Download `xhs60-<version>.bin` from the [releases page](https://github.com/dr-apple/xtreme-house-iplug-s60/releases).
2. Upload it with ESPHome, `<device>.yaml` is the previous configuration:

```bash
esphome upload <device>.yaml --device <ip-address> --file xhs60-<version>.bin
```

3. The device opens its setup network after 30 s, continue with *First start*.

**Never erase the whole flash.** It holds the factory calibration, without it the device measures less accurately. For the same reason there is no image for installation over USB. *Status* shows whether the calibration is present.

The ESPHome entry of the old device in Home Assistant is obsolete afterwards and can be deleted. The energy counter starts at 0.

Later updates run through the web interface or in Home Assistant with the [xtreme house](https://github.com/dr-apple/xtreme-house-integration) integration 0.1.47 or later.

## First start

1. Without Wi-Fi the device opens the open setup network `XHS60-Setup` (no password) after 30 s. It is switched off as soon as Wi-Fi is connected.
2. Open `http://192.168.4.1` and enter Wi-Fi and MQTT under *Settings → Network*. *Search Wi-Fi* lists the networks nearby, tap one to take over its name (from 0.1.1). The Wi-Fi needs WPA2 or better.

**Reset Wi-Fi:** Switch the power off and on five times in a row (each time within 10 s). Only the Wi-Fi credentials are deleted.

## Bluetooth proxy

*Settings → Bluetooth proxy → On* or the *Bluetooth-Proxy* switch in Home Assistant. The device restarts, the relay keeps its state.

Home Assistant integrates Bluetooth proxies through its ESPHome integration. The device speaks the Bluetooth part of that interface, ESPHome itself does not run on it. It shows up under *Settings → Devices & services* as a discovered ESPHome device “<name> Bluetooth”. Once added, it forwards nearby Bluetooth devices and connects up to three at a time.

- The proxy is off by default. Bluetooth is not running then and port 6053 is closed.
- The interface is **not encrypted** and has no password. Only enable it in your own trusted network. It cannot be used to switch anything.
- Wi-Fi and Bluetooth share one antenna. With the proxy enabled the web interface responds a little slower.
- While *Search Wi-Fi* is running (a few seconds), Bluetooth reception pauses.
- While Home Assistant connects to a Bluetooth device, reception pauses. With hardly reachable devices that is up to 20 seconds per attempt.

## Button

| Type | in the device | Home Assistant only |
|---|---|---|
| Single | toggles when pressed | reports `single` |
| Multi | single toggles; double, triple and long go to Home Assistant | reports all gestures |
| Off | button has no function | |

## Overload and countdown

If the power stays above the limit for 5 seconds (default 3500 W, at most 4000 W), the device switches off. The next switch-on command clears it. This does not replace a fuse.

When the countdown ends it switches over once: off if it is on, otherwise on. A restart cancels it.

**LED:** fast blinking = no Wi-Fi, slow blinking = no MQTT, three short flashes = overload. Otherwise off or showing the switch state, depending on the setting.

## Home Assistant

The device appears through MQTT discovery as one device with relay, button, measurements and settings. With the [xtreme house](https://github.com/dr-apple/xtreme-house-integration) integration 0.1.47 or later the button can be assigned to other modules.

`<id>` identifies the device, so several devices can be used side by side.

| Topic | Content |
|---|---|
| `xhs60_<id>/ch01/state`, `…/set` | relay `ON`/`OFF` |
| `xhs60_<id>/countdown/set` | seconds until switching, `0` cancels |
| `xhs60_<id>/maxp/set` | overload limit in W |
| `xhs60_<id>/bt/state`, `…/set` | Bluetooth proxy `ON`/`OFF` |
| `xhs60_<id>/meas/state` | measurements as JSON, see below |
| `xhs60_<id>_in/ch01/state` | button `ON`/`OFF`, when coupled only with “Taster mehrfach” |
| `xhs60_<id>_in/ch01/event/<gesture>` | `single`, `double`, `triple`, `long` |
| `xhs60_<id>_in/event` | all gestures as JSON |
| `xhs60_<id>/availability` | `online` or `offline` |

Home Assistant only applies the room when the device is first created, change it there afterwards.

### Measurements

`meas/state` is sent every 30 s and immediately on a clear change in power.

| Key | Content |
|---|---|
| `p`, `s`, `q` | power in W, apparent power in VA, reactive power in var |
| `a`, `v`, `pf` | current in A, voltage in V, power factor |
| `d`, `w`, `m`, `y`, `e` | energy today, week, month, year and total in kWh |
| `t`, `rssi` | chip temperature in °C, Wi-Fi signal in dBm |

Periods change at midnight. The device needs the time from the router or the internet for that. The counters are saved every 5 minutes, so a power failure costs at most the consumption of that time.

## HTTP API

| Endpoint | Method | Purpose |
|---|---|---|
| `/api/state` | GET | state, measurements, Bluetooth |
| `/api/relay?v=1` | POST | switch the relay |
| `/api/countdown?s=600` | POST | start the countdown, `0` cancels |
| `/api/input?v=1` | POST | simulate the button: `1`, `0`, `x` ends |
| `/api/config`, `/api/network` | GET / POST, POST | settings, Wi-Fi and MQTT |
| `/api/export`, `/api/import` | POST | backup |
| `/api/update?md5=…` | POST | upload firmware, the checksum is optional |
| `/api/reboot`, `/api/factory?ok=ja` | POST | restart, factory reset |

## Development

- `pio run -e release` builds the firmware for distribution, it never contains credentials.
- `pio run -e local` takes initial values from `src/secrets.h` (template: `src/secrets.h.example`). Do not share this build.
- `pio run -e sim` is for testing only: the load can be simulated through `/api/sim`.
- `pio run -e trial` builds a trial version with a second way to update and automatic return to the previous firmware, see `src/trial.h`. It contains credentials as well.
- Check logic and protocol on the computer: `c++ -std=c++17 test/test_logic.cpp -o t && ./t`, likewise `test/test_wifi.cpp`.

Pins: relay GPIO4, LED GPIO5, button GPIO9, CSE7766 metering chip on GPIO7 (4800 baud, 8E1).

## Credits

Pin and calibration details come from [firmware-liberator](https://github.com/adamsthws/firmware-liberator), the interface description from [aioesphomeapi](https://github.com/esphome/aioesphomeapi). No code from either is included. ESPHome belongs to the Open Home Foundation, this project is not affiliated with it.

## License

Free for private use, commercial use only with permission. See [LICENSE](LICENSE). The logo is excluded.
