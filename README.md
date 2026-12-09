# CYD-Wecker

Ein Wecker mit Internetradio für das „Cheap Yellow Display“ (Sunton ESP32-2432S024R, 2,4", 320×240, Touch), gebaut mit ESPHome. Bedient wird er am Touchdisplay oder über Home Assistant.

![Uhr](docs/imgs/01-uhr.png)

## Funktionen im Überblick

- Drei Weckzeiten mit eigenem Wochenrhythmus
- Sanftes Wecken: Sonnenaufgang über die Displaybeleuchtung, RGB-LED und ansteigende Lautstärke
- Schlummerfunktion
- Internetradio mit Schlaftimer
- Wetteranzeige (Open-Meteo)
- Rote Nachtansicht und Standby-Szene mit Sonne, Mond, Sternen, Vögeln und Wetter
- Automatische Helligkeit über den Lichtsensor, der sich selbst kalibriert
- WLAN abschaltbar, Uhrzeit dann von Hand einstellbar und von einer DS1307-Uhr gehalten
- Einbindung in Home Assistant

## Hauptbildschirm

Links stehen Uhrzeit und Datum, rechts das Wetter: aktuelle Temperatur, Himmel, Höchst- und Tiefstwert, Luftfeuchte und gefühlte Temperatur. Oben links wird die nächste Weckzeit angezeigt.

| Symbol | Funktion | Der Screen kommt von |
|---|---|---|
| Wecker (oben links) | Weckzeiten einstellen | links |
| Radio | Internetradio, leuchtet orange bei Wiedergabe, grau bei ausgeschaltetem WLAN | rechts |
| Zahnrad (oben rechts) | Einstellungen | rechts |
| WLAN | zeigt nur die Verbindung an | – |

Ist das WLAN in den Einstellungen ausgeschaltet, zeigt der Hauptbildschirm kein Wetter. Das Radio-Symbol ist grau, und ein Tippen darauf blendet für 3 Sekunden den Hinweis „Radio nicht verfügbar: WLAN ist aus“ ein.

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

Der Weckton lässt sich in den Einstellungen (Seite 3, **Alarmton**) wählen: **Bedside**, **Beep** (Standard), **Generic** oder **Stardust**. Der gewählte Ton läuft bis zum Ende und wird dann nach einer kurzen Pause wiederholt. In Home Assistant heißt die Auswahl **Alarmton** (Bereich Konfiguration). Zum Anhören taugt **Wecker Test**.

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

Während das Radio läuft, wird das Wetter nicht aktualisiert. Ohne WLAN ist das Radio nicht verfügbar; schaltest du das WLAN ab, während es spielt, stoppt es (ein klingelnder Alarm bleibt davon unberührt).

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
- **Wetter:** Die Szene zeigt das aktuelle Wetter von Open-Meteo animiert: Wolken, Nebel, Nieselregen, Regen, Schnee, Schauer und Gewitter mit Blitzen. Bei Bewölkung wird der Himmel grau, die Berge verschwinden im Dunst, und Sonne, Mond und Sterne werden gedämpft. Ohne WLAN oder bei abgeschalteter Wetteranzeige bleibt der Himmel klar. Die Taste **Wetter Test** (Bereich Diagnose) schaltet bei jedem Druck zum nächsten Wetter (klar, bewölkt, bedeckt, Nebel, Niesel, Regen, Schnee, Schauer, Gewitter) und danach zurück zum echten Wetter.

Die Szene steckt in `scene.h`. Dort stehen auch die Höhenprofile der Berge und die Farben (`DAY`, `NIGHT`, `HAZE` in `scene::update`).

## Helligkeit

Der Lichtsensor des Boards (LDR) passt die Displayhelligkeit an die Umgebung an. Der Schalter **Auto-Helligkeit** (Einstellungen, Seite 3, standardmäßig an) bestimmt die Helligkeit allein nach der Umgebung, von 25 % im Dunkeln (`AMBIENT_MIN`) bis 100 % im Hellen. **Standby-Helligkeit** und **Nacht-Helligkeit** gelten nur bei ausgeschalteter Auto-Helligkeit; mit ihr zeigen die beiden Zeilen in den Einstellungen „Auto“ und lassen sich nicht ändern. Alarm und Sonnenaufgang sind davon ausgenommen: Der Alarm ist immer voll hell, der Sonnenaufgang steigt von der Nacht-Helligkeit aus.

- **Selbstkalibrierung:** Der Wecker merkt sich die niedrigste und höchste Sensorspannung und zieht diesen Bereich langsam zurück (etwa 8 % pro Tag), damit ein einmaliger Ausreißer nicht ewig bleibt. Der gelernte Bereich wird stündlich im Flash gesichert. Der Bereich startet mit den Werten `AMBIENT_SEED_LOW` und `AMBIENT_SEED_HIGH` (0,14 V dunkel, 1,45 V hell) und weitet sich aus, wenn der Sensor mehr sieht. Ein gespeicherter Bereich, der schmaler ist als `AMBIENT_MIN_SPAN` (0,05 V), gilt als leer und wird durch die Startwerte ersetzt. Nach einem Tag mit hellem Tag und dunkler Nacht ist die Kalibrierung brauchbar.
- **Kurve:** Die Helligkeit folgt dem Licht nicht linear, sondern über eine sanfte Kurve, damit die Dämmerung natürlich wirkt.
- **Sensor invertiert:** Wird das Display dunkler, wenn es im Raum heller wird, den Schalter einschalten (Home Assistant, Bereich Konfiguration).
- **Lichtsensor zurücksetzen:** Die Taste (Bereich Diagnose) setzt den gelernten Bereich auf die Startwerte zurück, zum Beispiel nach einem Umzug in einen anderen Raum.
- **Home Assistant:** **Umgebungslicht** zeigt die Rohspannung, **Umgebungshelligkeit** die Position im gelernten Bereich in Prozent (beide im Bereich Diagnose). **Lichtsensor Minimum** und **Lichtsensor Maximum** zeigen den gelernten Bereich, **Display Helligkeit** die tatsächlich eingestellte Helligkeit des Displays. Damit lässt sich prüfen, warum die Helligkeit so ist, wie sie ist.

Flackert das Display durch das eigene Backlight, hilft ein höheres `AMBIENT_MIN`.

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

## WLAN und Uhrzeit

**WLAN** lässt sich in den Einstellungen (Seite 3) aus- und einschalten, zum Beispiel für den Nachttisch ohne Funk. Die Zeile zeigt „An, verbunden“ oder „Verbinde ...“. Der Zustand bleibt nach einem Neustart erhalten.

- **Abhängige Funktionen:** Wetteranzeige und Radio lassen sich nur nutzen, solange das WLAN an und verbunden ist. Ohne Verbindung zeigt die Zeile der Wetteranzeige „Kein WLAN“.
- **Uhrzeit einstellen:** Auf Seite 3 öffnet **Uhrzeit** eine Eingabe für Stunde, Minute, Tag, Monat und Jahr. Sie ist nur ohne WLAN-Verbindung bedienbar; mit Verbindung holt sich der Wecker die Zeit selbst. Die Zeitzone von ESPHome wird dabei berücksichtigt, die Minuten ändern also nie die Stunde. Eine gehaltene Taste wiederholt ihren Schritt.
- **DS1307:** Eine optionale Echtzeituhr am I2C-Bus (`GPIO21` SDA, `GPIO22` SCL, in der YAML als `PIN_I2C_SDA` und `PIN_I2C_SCL`) hält die Zeit über Neustart und Stromausfall. Beim Start wird sie gelesen, und jede Synchronisation über Home Assistant oder sntp schreibt sie zurück. Ohne Baustein läuft der Wecker wie bisher.

## Einstellungen

| Seite 1 | Seite 2 | Seite 3 |
|---|---|---|
| ![Einstellungen 1](docs/imgs/06-einstellungen-1.png) | ![Einstellungen 2](docs/imgs/07-einstellungen-2.png) | ![Einstellungen 3](docs/imgs/08-einstellungen-3.png) |

Mit **Seite** blätterst du weiter. Auf Seite 3 öffnet **Standort** die Eingabe von Breiten- und Längengrad. Er bestimmt Wetter, Sonnenstand und damit die Standby-Szene. **Uhrzeit** öffnet die manuelle Zeiteingabe (siehe [WLAN und Uhrzeit](#wlan-und-uhrzeit)). Pro Zeile gibt es die Schritte **-10, -1, -0,1, +0,1, +1, +10**. Eine gehaltene Taste wiederholt ihren Schritt etwa zehnmal pro Sekunde.

| Einstellung | Standard |
|---|---|
| Standby-Szene | An |
| Standby-Helligkeit | 40 % |
| Standby nach | 3 min |
| Wetteranzeige | An (nur mit WLAN) |
| Schlummerzeit | 9 min |
| Lautstärke (Weckton) | 70 % |
| Sonnenaufgang | 15 min |
| Nacht ab / bis | 22 / 6 Uhr |
| Nacht-Helligkeit | 20 % |
| Auto-Helligkeit | An |
| Bildschirm drehen | Aus |
| WLAN | An |
| Alarmton | Beep |
| Standort | 51,05 / 13,74 |

Die vierte und letzte Seite zeigt technische Informationen und lässt sich nicht ändern. Sie wird alle 2 Sekunden aktualisiert:

| Zeile | Inhalt |
|---|---|
| Firmware | Version aus der YAML (`version`) |
| Autor | Autor aus der YAML (`author_name`) |
| Build | Datum und Uhrzeit des Kompilierens |
| ESPHome | Version von ESPHome, mit der gebaut wurde |
| IP-Adresse | IPv4-Adresse im WLAN |
| WLAN | Netzwerkname und Signalstärke, sonst „nicht verbunden“ oder „aus“ |
| MAC-Adresse | MAC des Boards |
| Betriebszeit | Zeit seit dem letzten Start (Tage, Stunden:Minuten:Sekunden) |
| Speicher | Freier interner RAM, dahinter der niedrigste Wert seit dem Start |

Wecker, Einstellungen, Standort und Uhrzeit schließen sich nach 30 Sekunden ohne Eingabe, das Radio nur nachts. Alle Werte bleiben nach einem Neustart erhalten.

## Home Assistant

Der Wecker wird als ESPHome-Gerät eingebunden und stellt bereit:

- je Wecker: Zeit, Ein/Aus, Tage, Name (Bereich Konfiguration)
- **Schlummern**, **Wecker Stopp** (Tasten), **Wecker Test**, **Vogelflug Test**, **Wetter Test** und **Lichtsensor zurücksetzen** (Tasten, Bereich Diagnose)
- **Wecker klingelt** (Binärsensor, z. B. für Licht-Automationen)
- Mediaplayer **Radio**
- die Einstellungen und den Standort (Bereich Konfiguration), darunter die Schalter **Auto-Helligkeit**, **WLAN** und **Sensor invertiert**
- **Umgebungslicht** und **Umgebungshelligkeit** (Sensoren, Bereich Diagnose)
- die Infos der letzten Einstellungsseite als Diagnose-Entitäten: **Firmware**, **Autor**, **Build**, **ESPHome Version**, **IP-Adresse**, **WLAN Name**, **WLAN Signal**, **MAC-Adresse**, **Betriebszeit**, **Freier Speicher** und **Freier Speicher Minimum**
- die acht Radiosender als Name und URL (Bereich Konfiguration)

Die Uhrzeit holt sich der Wecker zuerst von Home Assistant, solange die API-Verbindung steht; ist sie nicht verbunden, läuft er über sntp weiter. Der Wecker funktioniert auch ohne Home Assistant. Für Uhrzeit, Wetter und Radio braucht er eine Internetverbindung, es sei denn, das WLAN ist aus und die Uhrzeit wird von Hand gestellt.

## Firmware-Update

Bei einem Update über WLAN (OTA) zeigt das Display einen Fortschrittsbalken mit Prozentzahl und den Hinweis „Bitte nicht ausschalten“. Danach startet der Wecker neu. Das Update blockiert die Anzeige zwischendurch, der Balken wird deshalb nach jedem Schritt sofort neu gezeichnet. Das ESPHome-OTA ist verschlüsselt (Schlüssel der API); das unverschlüsselte Update der Weboberfläche ist abgeschaltet.

## Installation

Voraussetzung ist ESPHome 2026.11.0 oder neuer. Die YAML-Datei ist in Abschnitte mit Kopfzeilen und Links zur ESPHome-Dokumentation gegliedert; alle Pins und die Parameter des Lichtsensors stehen oben unter `substitutions`.

```
CYD-Alarm-Clock/
├── CYD-Alarm-Clock.yaml   # hardware, Wi-Fi, time, weather, screens, alarm logic, radio, light sensor
├── secrets.yaml           # your credentials (not part of the project)
├── components/            # dac_speaker, icy_info
├── scene.h                # standby scene (sky, sun, moon, mountains, birds, weather)
├── sounds/                # alarm tones (alarm-bedside, alarm-beep, alarm-generic, alarm-stardust)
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
| Display wird bei Licht dunkler | Schalter **Sensor invertiert** einschalten |
| Helligkeit passt nicht zum Raum | **Lichtsensor zurücksetzen** drücken und einen Tag lang neu lernen lassen |
| Uhrzeit nicht einstellbar | Die Eingabe geht nur ohne WLAN-Verbindung: WLAN in den Einstellungen ausschalten |
| Radio oder Wetter nicht verfügbar | WLAN in den Einstellungen einschalten und auf „An, verbunden“ warten |

## Grenzen

Das Board hat kein PSRAM, Arbeitsspeicher und Flash sind knapp. Der Weckton läuft über denselben Audio-Player wie das Radio. Startet dieser nicht, gibt es keinen Ersatzton, verlass dich bei wichtigen Terminen also nicht allein auf diesen Wecker, bevor er sich bewährt hat.