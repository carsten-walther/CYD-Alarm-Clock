# CYD-Wecker

Ein Wecker mit Internetradio für das „Cheap Yellow Display“ (Sunton ESP32-2432S024R, 2,4", 320×240, Touch), gebaut mit ESPHome. Bedient wird er am Touchdisplay oder über Home Assistant.

![Uhr](docs/imgs/01-uhr.png)

## Funktionen im Überblick

- Drei Weckzeiten mit eigenem Wochenrhythmus
- Sanftes Wecken: Sonnenaufgang über die Displaybeleuchtung, RGB-LED und ansteigende Lautstärke
- Schlummerfunktion
- Internetradio mit Schlaftimer
- Wetteranzeige (Open-Meteo)
- Rote Nachtansicht und Standby-Szene mit Sonne, Mond, Sternen und Vögeln
- Einbindung in Home Assistant

## Hauptbildschirm

Links stehen Uhrzeit und Datum, rechts das Wetter: aktuelle Temperatur, Himmel, Höchst- und Tiefstwert, Luftfeuchte und gefühlte Temperatur. Oben links wird die nächste Weckzeit angezeigt.

| Symbol | Funktion | Der Screen kommt von |
|---|---|---|
| Wecker (oben links) | Weckzeiten einstellen | links |
| Radio | Internetradio, leuchtet orange bei Wiedergabe | rechts |
| Zahnrad (oben rechts) | Einstellungen | rechts |
| WLAN | zeigt nur die Verbindung an | – |

Der Zurück-Pfeil eines Screens zeigt immer in Richtung Hauptbildschirm.

## Wecker

![Wecker](docs/imgs/04-wecker.png)

Mit **Seite** wechselst du zwischen Wecker 1 bis 3.

| Zeile | Bedeutung |
|---|---|
| Aktiv | Wecker an oder aus |
| Stunde | Weckstunde |
| Minute | in 5-Minuten-Schritten |
| Tage | Einmal, Jeden Tag, Mo-Fr, Sa+So |

Ein Wecker mit „Einmal“ schaltet sich nach dem Auslösen selbst aus. Jeder Wecker kann in Home Assistant einen Namen bekommen, der beim Alarm angezeigt wird.

## Alarm

![Alarm](docs/imgs/10-alarm.png)

1. **Vor der Weckzeit** wird das Display langsam heller (Sonnenaufgang, Standard 15 Minuten).
2. **Beim Alarm** läuft der Weckton. Die Lautstärke steigt innerhalb einer Minute auf den eingestellten Wert, die RGB-LED wird im selben Zeitraum warmweiß heller. Ein laufendes Radio wird beendet.
3. **Schlummern** unterbricht den Alarm für die eingestellte Zeit (Standard 9 Minuten).
4. **Stopp** muss gedrückt gehalten werden, damit der Alarm nicht versehentlich endet.

Während des Schlummerns beendet langes Drücken auf den Hauptbildschirm den Alarm ganz. Ohne Reaktion hört er nach 30 Minuten von selbst auf.

## Radio

![Radio](docs/imgs/05-radio.png)

- Vorheriger Sender, Start/Stopp, nächster Sender
- Lautstärke in 5-%-Schritten
- Titel und Bitrate, sofern der Sender sie mitliefert
- **Schlaftimer:** jedes Tippen wechselt zwischen 15, 30, 45, 60, 90 Minuten und aus

Während das Radio läuft, wird das Wetter nicht aktualisiert.

Die Senderliste wird in Home Assistant gepflegt, siehe [Radiosender pflegen](#radiosender-pflegen).

## Nachtansicht

![Nacht](docs/imgs/02-nacht.png)

Zwischen „Nacht ab“ und „Nacht bis“ (Standard 22 bis 6 Uhr) zeigt der Wecker nur große rote Ziffern und die nächste Weckzeit bei geringer Helligkeit.

- Ein Tippen zeigt für 15 Sekunden den Hauptbildschirm, weiterhin gedimmt.
- Die Nachtansicht hat Vorrang vor dem Standby.
- Änderungen an den Nachtzeiten wirken erst nach dem Verlassen der Einstellungen.

## Standby

![Standby](docs/imgs/03-standby.png)

Nach 3 Minuten ohne Eingabe zeigt der Standby eine Berglandschaft, deren Himmel dem echten Sonnenstand am eingestellten Standort folgt. Unten rechts bleibt die Uhrzeit sichtbar. Ein Tippen führt zurück zur Uhr. Während Sonnenaufgang, Alarm und Schlummern gibt es keinen Standby. In den Einstellungen lässt sich die Szene mit **Standby-Szene** abschalten.

- **Sonne:** geht hinter den Bergen auf, zieht über den Himmel und geht wieder unter. Auf- und Untergang werden aus Standort und Datum berechnet. Im Winter ist der Bogen flacher, nahe am Horizont wird die Sonne orange.
- **Mond:** zieht nachts auf demselben Weg.
- **Himmel:** Farbverlauf von Nachtblau über Dämmerung bis Tagblau.
- **Berge:** drei Bergketten, die nicht als Bild gespeichert, sondern im Code gezeichnet werden. Tagsüber sind sie blaugrau, nachts dunkelblau. Bei Sonnenauf- und -untergang nehmen sie die Farbe des Himmels am Horizont an, die hinteren Ketten am stärksten.
- **Sterne:** kommen mit der Dämmerung heraus, vereinzelt funkelt einer.
- **Vögel:** tagsüber (Sonne mehr als 1° über dem Horizont) kommt nach einer zufälligen Pause von 10 Sekunden bis 7 Minuten ein Schwarm von 1 bis 7 Vögeln vorbei. Jeder Vogel hat eigene Höhe, Geschwindigkeit und Flügelschlag. Im Winter gibt es sie nur zwischen etwa 8:30 und 15:30 Uhr. Zum Testen öffnet die Taste **Vogelflug Test** (Home Assistant, Bereich Diagnose) die Szene und schickt sofort einen Schwarm los, unabhängig von der Tageszeit.

Die Szene steckt in `scene.h`. Dort stehen auch die Höhenprofile der Berge und die Farben (`DAY`, `NIGHT`, `HAZE` in `scene::update`).

## Bildschirm drehen

In den Einstellungen (Seite 3) dreht "Bildschirm drehen" Anzeige und Touch um 180 Grad, zum Beispiel wenn das USB-Kabel auf der anderen Seite sitzen soll. Die Einstellung bleibt nach einem Neustart erhalten. Die Drehung übernimmt der Display-Controller selbst, sie kostet keinen Arbeitsspeicher.

## Radiosender pflegen

Die Senderliste steckt nicht mehr fest in der YAML-Datei. Für acht Plätze gibt es in Home Assistant je zwei Konfigurationsfelder:

- **Sender 1 Name** bis **Sender 8 Name** (bis 24 Zeichen)
- **Sender 1 URL** bis **Sender 8 URL** (bis 255 Zeichen)

Eine Änderung wirkt innerhalb einer Sekunde auf dem Radio-Screen. Plätze ohne URL werden übersprungen, ein Platz ohne Namen heißt "Sender n". Sind alle URLs leer, zeigt das Radio "Kein Sender" und startet nichts.

- Es funktionieren nur `http://`-Adressen (MP3-Streams). TLS passt nicht neben den Audio-Decoder.
- Die Werte liegen im Flash des Geräts. Die vier Sender in der YAML (`initial_value`) sind nur die Vorbelegung beim ersten Start. Spätere Änderungen dort wirken erst, wenn die Werte in Home Assistant geleert oder das Gerät frisch geflasht wird.
- Die Felder lassen sich auch über die Weboberfläche von ESPHome ändern, falls diese aktiviert ist, und über Automationen setzen (`text.set_value`).

## Einstellungen

| Seite 1 | Seite 2 | Seite 3 |
|---|---|---|
| ![Einstellungen 1](docs/imgs/06-einstellungen-1.png) | ![Einstellungen 2](docs/imgs/07-einstellungen-2.png) | ![Einstellungen 3](docs/imgs/08-einstellungen-3.png) |

Mit **Seite** blätterst du weiter. Auf Seite 3 öffnet **Standort** die Eingabe von Breiten- und Längengrad. Er bestimmt Wetter, Sonnenstand und damit die Standby-Szene. Pro Zeile gibt es die Schritte **-10, -1, -0,1, +0,1, +1, +10**. Eine gehaltene Taste wiederholt ihren Schritt etwa zehnmal pro Sekunde.

| Einstellung | Standard |
|---|---|
| Standby-Szene | An |
| Standby-Helligkeit | 40 % |
| Standby nach | 3 min |
| Wetteranzeige | An |
| Schlummerzeit | 9 min |
| Lautstärke (Weckton) | 70 % |
| Sonnenaufgang | 15 min |
| Nacht ab / bis | 22 / 6 Uhr |
| Nacht-Helligkeit | 20 % |
| Bildschirm drehen | Aus |
| Standort | 51,05 / 13,74 |

Wecker, Einstellungen und Standort schließen sich nach 30 Sekunden ohne Eingabe, das Radio nur nachts. Alle Werte bleiben nach einem Neustart erhalten.

## Home Assistant

Der Wecker wird als ESPHome-Gerät eingebunden und stellt bereit:

- je Wecker: Zeit, Ein/Aus, Tage, Name (Bereich Konfiguration)
- **Schlummern**, **Wecker Stopp** (Tasten), **Wecker Test** (Taste, Bereich Diagnose)
- **Wecker klingelt** (Binärsensor, z. B. für Licht-Automationen)
- Mediaplayer **Radio**
- die Einstellungen und den Standort (Bereich Konfiguration)
- die acht Radiosender als Name und URL (Bereich Konfiguration)

Die Uhrzeit holt sich der Wecker zuerst von Home Assistant, solange die API-Verbindung steht; ist sie nicht verbunden, läuft er über sntp weiter. Der Wecker funktioniert auch ohne Home Assistant. Für Uhrzeit, Wetter und Radio braucht er eine Internetverbindung.

## Installation

Voraussetzung ist ESPHome 2026.11.0 oder neuer.

```
CYD-Alarm-Clock/
├── CYD-Alarm-Clock.yaml   # hardware, Wi-Fi, weather, screens, alarm logic, radio
├── secrets.yaml           # your credentials (not part of the project)
├── components/            # dac_speaker, icy_info
├── scene.h                # standby scene (sky, sun, moon, mountains, birds)
├── sounds/                # alarm tone
└── docs/imgs/             # screenshots for this file
```

`secrets.yaml` anlegen:

```yaml
wifi_ssid: "..."
wifi_password: "..."
wifi_ap_password: "..."   # fallback access point, at least 8 characters
api_encryption_key: "..." # 32 bytes, base64: openssl rand -base64 32
```

Beim ersten Mal per USB flashen:

```bash
esphome run CYD-Alarm-Clock.yaml
```

Spätere Änderungen gehen per WLAN. Änderungen im Abschnitt `esp32:` erfordern wieder USB.

## Fehlersuche

| Problem | Abhilfe |
|---|---|
| Streifen oder Bildfehler | `data_rate` in `CYD-Alarm-Clock.yaml` auf `40MHz` setzen |
| Board startet nicht | `flash_mode` und `flash_frequency` entfernen, per USB flashen |
| `getaddrinfo() returns 202` | Der DNS-Server antwortet nicht; Netzwerk bzw. DNS prüfen |
| Alarm bleibt stumm | Mit **Wecker Test** prüfen und ins Log schauen |

## Grenzen

Das Board hat kein PSRAM, Arbeitsspeicher und Flash sind knapp. Der Weckton läuft über denselben Audio-Player wie das Radio. Startet dieser nicht, gibt es keinen Ersatzton, verlass dich bei wichtigen Terminen also nicht allein auf diesen Wecker, bevor er sich bewährt hat.