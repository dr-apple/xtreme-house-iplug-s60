# xtreme house iPlug S60

[English](README.md) · **Deutsch**

![xtreme house](brand/logo.png)

Eigene Firmware für den Zwischenstecker Sonoff S60 (ESP32-C3): schalten, Leistung messen, Verbrauch zählen und auf Wunsch Bluetooth-Proxy für Home Assistant.
Weboberfläche, Update und Sicherung stammen aus [xtreme-house-core](https://github.com/dr-apple/xtreme-house-core) und sehen aus wie bei allen xtreme-house-Modulen.

> **Stand 0.1.2.** Läuft auf vier S60, drei davon direkt von ESPHome per WLAN umgestellt. Ausführlich auf einem S60 geprüft: Relais, Taster, Messung mit Last bis etwa 2 kW, Zähler, Countdown, WLAN-Update, Bluetooth-Proxy und Home Assistant. Die Messwerte sind nicht mit einem geeichten Gerät verglichen. Die Erstinstallation von ESPHome aus ist mit dieser Version nicht erneut geprüft. Geht dabei etwas schief, hilft nur Öffnen und seriell flashen. Vorher den Speicher sichern.

## Funktionen

- **Relais** mit einstellbarem Einschaltverhalten nach Stromausfall. Bei Neustart und Update bleibt der Schaltzustand ohne Unterbrechung erhalten
- **Messung** von Leistung, Stromstärke, Spannung, Schein- und Blindleistung und Leistungsfaktor, mit der Kalibrierung ab Werk
- **Verbrauch** heute, Woche, Monat, Jahr und gesamt
- **Taster** einzeln oder mehrfach (einzeln, doppelt, dreifach, lang). Schaltet direkt im Gerät, auch ohne WLAN, oder meldet sich nur bei Home Assistant
- **Bluetooth-Proxy** für Home Assistant, in den Einstellungen ein- und ausschaltbar
- **Überlastschutz** mit einstellbarer Grenze und **Countdown**
- MQTT-Discovery, Raum wird als Bereich übergeben
- Weboberfläche auf Deutsch und Englisch, hell und dunkel, optional mit Passwort
- Im Netzwerk unter dem Gerätenamen erreichbar, z. B. `http://kueche-licht.local`, ohne Namen unter `http://xhs60-<id>.local` (ab 0.1.2)
- Sicherung der Einstellungen, Zugangsdaten verschlüsselt

## Weboberfläche

| Steuerung | Status | Einstellungen |
|---|---|---|
| ![Steuerung](docs/images/web-steuerung.jpg) | ![Status](docs/images/web-status.jpg) | ![Einstellungen](docs/images/web-einstellungen.jpg) |

## Installation

Die Firmware wird über WLAN auf ein S60 gespielt, auf dem schon **ESPHome** läuft. Wie ESPHome auf das Gerät kommt, beschreibt [firmware-liberator](https://github.com/adamsthws/firmware-liberator).

1. `xhs60-<version>.bin` von der [Release-Seite](https://github.com/dr-apple/xtreme-house-iplug-s60/releases) laden.
2. Mit ESPHome übertragen, `<gerät>.yaml` ist die bisherige Konfiguration:

```bash
esphome upload <gerät>.yaml --device <ip-adresse> --file xhs60-<version>.bin
```

3. Das Gerät öffnet nach 30 s sein Setup-Netz, weiter mit *Erste Inbetriebnahme*.

**Den Speicher nie vollständig löschen.** Darin liegt die Kalibrierung ab Werk, ohne sie misst das Gerät ungenauer. Aus demselben Grund gibt es kein Abbild für die Installation über USB. Ob die Kalibrierung vorhanden ist, steht unter *Status*.

Der ESPHome-Eintrag des alten Geräts in Home Assistant ist danach überholt und kann gelöscht werden. Der Energiezähler beginnt bei 0.

Spätere Updates laufen über die Weboberfläche oder in Home Assistant mit der Integration [xtreme house](https://github.com/dr-apple/xtreme-house-integration) ab 0.1.47.

## Erste Inbetriebnahme

1. Ohne WLAN öffnet das Gerät nach 30 s das offene Setup-Netz `XHS60-Setup` (ohne Passwort). Es schaltet sich ab, sobald ein WLAN verbunden ist.
2. `http://192.168.4.1` öffnen und unter *Einstellungen → Netzwerk* WLAN und MQTT eintragen. *WLAN suchen* zeigt die Netze in der Nähe, antippen übernimmt den Namen (ab 0.1.1). Das WLAN braucht mindestens WPA2.

**WLAN zurücksetzen:** Fünfmal kurz hintereinander den Strom aus- und einschalten (jeweils unter 10 s). Nur die WLAN-Daten werden gelöscht.

## Bluetooth-Proxy

*Einstellungen → Bluetooth-Proxy → An* oder der Schalter *Bluetooth-Proxy* in Home Assistant. Das Gerät startet dabei neu, das Relais bleibt unverändert.

Home Assistant bindet Bluetooth-Proxys über die ESPHome-Integration ein. Das Gerät spricht dafür den Bluetooth-Teil dieser Schnittstelle, ESPHome selbst läuft nicht darauf. Es erscheint unter *Einstellungen → Geräte & Dienste* als neu gefundenes ESPHome-Gerät „<Name> Bluetooth“. Nach dem Hinzufügen reicht es Bluetooth-Geräte aus der Umgebung weiter und verbindet bis zu drei gleichzeitig.

- Ausgeliefert ist der Proxy aus. Dann läuft kein Bluetooth, und der Port 6053 ist geschlossen.
- Die Schnittstelle ist **nicht verschlüsselt** und hat kein Passwort. Nur im eigenen, vertrauenswürdigen Netz einschalten. Schalten lässt sich darüber nichts.
- WLAN und Bluetooth teilen sich eine Antenne. Mit Proxy reagiert die Weboberfläche etwas langsamer.
- Während *WLAN suchen* läuft (wenige Sekunden), pausiert der Bluetooth-Empfang.
- Während Home Assistant sich mit einem Bluetooth-Gerät verbindet, pausiert der Empfang. Bei schlecht erreichbaren Geräten sind das bis zu 20 Sekunden je Versuch.

## Taster

| Art | im Gerät | nur Home Assistant |
|---|---|---|
| Einzel | schaltet beim Drücken um | meldet `single` |
| Mehrfach | einzeln schaltet um; doppelt, dreifach und lang gehen an Home Assistant | meldet alle Gesten |
| Aus | Taster ohne Funktion | |

## Überlast und Countdown

Liegt die Leistung 5 Sekunden über der Grenze (Standard 3500 W, höchstens 4000 W), schaltet das Gerät aus. Der nächste Einschaltbefehl hebt die Sperre auf. Das ersetzt keine Sicherung.

Der Countdown schaltet nach Ablauf einmal um: aus, wenn eingeschaltet ist, sonst ein. Ein Neustart bricht ihn ab.

**LED:** schnelles Blinken = kein WLAN, langsames Blinken = kein MQTT, dreimal kurz = Überlast. Sonst aus oder als Anzeige des Schaltzustands, je nach Einstellung.

## Home Assistant

Das Gerät erscheint über MQTT-Discovery als ein Gerät mit Relais, Taster, Messwerten und Einstellungen. Mit der Integration [xtreme house](https://github.com/dr-apple/xtreme-house-integration) ab 0.1.47 lässt sich der Taster anderen Modulen zuordnen.

`<id>` ist die Kennung des Geräts, dadurch sind mehrere Geräte nebeneinander möglich.

| Topic | Inhalt |
|---|---|
| `xhs60_<id>/ch01/state`, `…/set` | Relais `ON`/`OFF` |
| `xhs60_<id>/countdown/set` | Sekunden bis zum Umschalten, `0` bricht ab |
| `xhs60_<id>/maxp/set` | Überlast-Grenze in W |
| `xhs60_<id>/bt/state`, `…/set` | Bluetooth-Proxy `ON`/`OFF` |
| `xhs60_<id>/meas/state` | Messwerte als JSON, siehe unten |
| `xhs60_<id>_in/ch01/state` | Taster `ON`/`OFF`, gekoppelt nur mit „Taster mehrfach“ |
| `xhs60_<id>_in/ch01/event/<geste>` | `single`, `double`, `triple`, `long` |
| `xhs60_<id>_in/event` | alle Gesten als JSON |
| `xhs60_<id>/availability` | `online` oder `offline` |

Den Raum übernimmt Home Assistant nur beim ersten Anlegen, später dort am Gerät ändern.

### Messwerte

`meas/state` kommt alle 30 s und sofort bei deutlicher Leistungsänderung.

| Schlüssel | Inhalt |
|---|---|
| `p`, `s`, `q` | Leistung in W, Scheinleistung in VA, Blindleistung in var |
| `a`, `v`, `pf` | Stromstärke in A, Spannung in V, Leistungsfaktor |
| `d`, `w`, `m`, `y`, `e` | Verbrauch heute, Woche, Monat, Jahr und gesamt in kWh |
| `t`, `rssi` | Chip-Temperatur in °C, WLAN-Signal in dBm |

Der Zeitraum wechselt um Mitternacht. Dafür braucht das Gerät die Uhrzeit vom Router oder aus dem Internet. Die Zählerstände werden alle 5 Minuten gespeichert, ein Stromausfall kostet also höchstens den Verbrauch dieser Zeit.

## HTTP-API

| Endpunkt | Methode | Zweck |
|---|---|---|
| `/api/state` | GET | Zustand, Messwerte, Bluetooth |
| `/api/relay?v=1` | POST | Relais schalten |
| `/api/countdown?s=600` | POST | Countdown starten, `0` bricht ab |
| `/api/input?v=1` | POST | Taster simulieren: `1`, `0`, `x` beendet |
| `/api/config`, `/api/network` | GET / POST, POST | Einstellungen, WLAN und MQTT |
| `/api/export`, `/api/import` | POST | Sicherung |
| `/api/update?md5=…` | POST | Firmware hochladen, die Prüfsumme ist optional |
| `/api/reboot`, `/api/factory?ok=ja` | POST | Neustart, Werkseinstellungen |

## Entwicklung

- `pio run -e release` baut die Firmware zum Verteilen, sie enthält nie Zugangsdaten.
- `pio run -e local` übernimmt Startwerte aus `src/secrets.h` (Vorlage: `src/secrets.h.example`). Diesen Bau nicht weitergeben.
- `pio run -e sim` ist nur zum Testen: Die Last lässt sich über `/api/sim` simulieren.
- `pio run -e trial` baut eine Probefassung mit zweitem Update-Weg und automatischer Rückkehr zur vorigen Firmware, siehe `src/trial.h`. Auch sie enthält Zugangsdaten.
- Logik und Protokoll am Rechner prüfen: `c++ -std=c++17 test/test_logic.cpp -o t && ./t`, ebenso `test/test_wifi.cpp`.

Anschlüsse: Relais GPIO4, LED GPIO5, Taster GPIO9, Messchip CSE7766 an GPIO7 (4800 Baud, 8E1).

## Dank

Die Angaben zu Anschlüssen und Kalibrierung stammen aus [firmware-liberator](https://github.com/adamsthws/firmware-liberator), die Beschreibung der Schnittstelle aus [aioesphomeapi](https://github.com/esphome/aioesphomeapi). Code daraus ist nicht enthalten. ESPHome gehört der Open Home Foundation, dieses Projekt steht nicht in Verbindung damit.

## Lizenz

Privat frei nutzbar, kommerzielle Nutzung nur mit Zustimmung. Siehe [LICENSE](LICENSE). Das Logo ist davon ausgenommen.
