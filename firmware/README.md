# MiniCasino v12 auf dem ESP32-S3

Die neue Version läuft nur noch auf dem 2,8-Zoll-Touchdisplay mit ESP32-S3 (diymore ES3C28P). Der Arduino Uno aus v11 wird nicht mehr gebraucht. „Arduino“ taucht im Code nur noch als Name der Programmier-Bibliothek für den ESP32 auf (arduino-esp32 von Espressif), nicht als Board.

## Aufspielen

1. [VS Code](https://code.visualstudio.com) mit der Erweiterung **PlatformIO** installieren (oder nur PlatformIO Core).
2. Repo holen und auf den Branch `esp32-neu` wechseln:
   ```
   git clone https://github.com/BBZ-AIFS51/LF7-MiniCasino
   cd LF7-MiniCasino
   git checkout esp32-neu
   ```
3. Display per USB-C anstecken und im Ordner `firmware` aufspielen:
   ```
   pio run -t upload
   ```
   Beim ersten Mal lädt PlatformIO den ESP32-Compiler, das dauert ein paar Minuten.

Konten, Kontostände und Einstellungen bleiben beim Aufspielen erhalten (sie liegen im Flash-Bereich NVS).

## Spiele

24 Spiele, die Startseite scrollt nach unten:

| | | | |
|---|---|---|---|
| Roulette | Slots | Blackjack | Mines |
| Crash | Hi-Lo | Plinko (3 Risikostufen) | Würfel (Unter/Über) |
| Münzwurf (mit Verdoppeln) | Limbo | Turm (3 Stufen) | Ballon |
| Keno | Rubbellos | Glücksrad | Rennen |
| Poker (Jacks or Better) | Baccarat | Krieg | Hütchen |
| Sic Bo | Sieben (Unter/Über 7) | Schnick (Schere, Stein, Papier) | Elfmeter |

Jedes Spiel zahlt im Schnitt 95 bis 98 % zurück; die Regeln stehen jeweils in `src/games/*_rules.h` und werden beim Bauen geprüft (`static_assert`).

Bedienung: Knöpfe halten mindestens 12 px Abstand zum Bildschirmrand, weil man im Gehäuse den äußersten Rand schlecht trifft. Zurück geht mit dem Pfeil oben links oder durch Wischen nach rechts.

Wer pleite ist, tippt 250-mal auf den Kreis und bekommt 1.000 Chips (beides im Web-Admin einstellbar).

## Konten mit NFC (Multi Edition)

Den Kartenleser (PN532 V3) gibt es auf zwei Wegen: als eigenes Gerät per Funk oder direkt am Display. Das Casino merkt selbst, was da ist.

### Kartenleser per Funk (ohne Löten)

Ein zweiter ESP32-S3 ohne Display, zum Beispiel der aus dem Freenove-Kit, trägt den PN532 und funkt jede Karte per **ESP-NOW** ans Casino. Das ist eine direkte Verbindung von Chip zu Chip, ohne Router und ohne Schul-WLAN, fest auf Kanal 6. Der Web-Admin kann gleichzeitig laufen.

![Kartenleser per Funk](docs/kartenleser.png)

| PN532 | zweiter ESP32-S3 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | GPIO 4 |
| SCL | GPIO 5 |

1. DIP-Schalter am PN532: 1 an, 2 aus (I2C).
2. Leser-Firmware aufspielen: `pio run -e leser -t upload`. Sind beide Boards gleichzeitig angesteckt, den Port mit `--upload-port COMx` angeben.
3. Casino-Firmware wie gewohnt: `pio run -t upload`. Findet das Casino am Board keinen Leser, hört es auf den Funk.
4. Beide brauchen Strom (zwei USB-Anschlüsse). Die LED an GPIO 2 des Lesers blinkt bei jeder Karte und leuchtet 1 s, wenn das Casino sie bestätigt hat. Blinkt sie alle 5 s kurz, findet der Leser den PN532 nicht.

Im Profil steht „Karte auflegen zum Anmelden“, sobald der Leser sich meldet (er sendet alle 2 s ein Lebenszeichen). Die Zeichnung erzeugt `tools/make_reader_guide.py`.

### Kartenleser direkt am Display

Leser: **PN532 V3**, an die I2C-Buchse des Displays (1,25 mm, 4 Pins).

![NFC-Leser anschließen](docs/nfc_anschluss.png)

| PN532 | Display (I2C-Buchse, von Pin 1 an) |
|---|---|
| VCC | 3.3V |
| GND | GND |
| SCL | IO15 (SCL) |
| SDA | IO16 (SDA) |

Die Beschriftung steht auf der Display-Rückseite neben der Buchse; nach Namen verbinden, nicht nach der Farbe am Kabel. DIP-Schalter am PN532 auf **I2C**: Schalter 1 an, Schalter 2 aus. Der Leser teilt sich den Bus mit dem Touch (Adresse 0x24). Die Zeichnung erzeugt `tools/make_nfc_guide.py`.

So funktioniert es:
- Ohne Karte wird nicht gespielt: Nach dem Einschalten kommt die Anmeldung („Karte an den Leser halten“).
- Der Kartenleser ist Pflicht (Mini-Box per Funk oder direkt am Board).
- Eine neue Karte bekommt beim ersten Auflegen ein eigenes Konto mit Startguthaben („Spieler 2“, umbenennen im Web-Admin).
- Karte auflegen = anmelden. Mitten in einem Spiel wechselt das Konto nicht; erst zurück zur Auswahl.
- Abmelden: oben links auf den Namen tippen, dann „Abmelden“. Nach 15 Minuten ohne Berührung meldet sich das Casino selbst ab.

## Bildschirmschoner und Nachbilder

Das Display ist ein LCD (IPS). Zeigt es sehr lange dasselbe Bild, bleibt ein schwaches Nachbild, das wieder verschwindet. Dagegen:
- Nach 3 Minuten ohne Berührung kommt der Schoner: dunkel, gedimmt, das Logo wandert. Tippen oder Karte auflegen weckt.
- Nach 15 Minuten geht das Licht aus, und wer angemeldet war, wird abgemeldet.
- Einstellungen → Bildschirm → **Auffrischen**: 2 Minuten wechselnde Vollfarben löschen ein vorhandenes Nachbild.

## Statistik

Oben links auf den Namen tippen. Vier Seiten:
- **Gesamt**: Runden, gewonnen, eingesetzt, Bilanz, wie oft pleite, wie oft Nachschub
- **Rekorde**: größter Gewinn, höchster Kontostand, höchster Einsatz, längste Siegesserie, bester Faktor, Lieblingsspiel
- **Spiele**: Runden, Siegquote und bester Gewinn je Spiel
- **Bestenliste**: alle Konten nach Kontostand, dazu größter Gewinn und wer am öftesten pleite war

## Web-Admin

Einstellungen (Zahnrad) → Web-Admin → WLAN einschalten. Das Casino macht ein eigenes WLAN `MiniCasino-XXXX` auf; Passwort und QR-Code stehen auf dem Display. Mit dem Handy verbinden, dann öffnet sich die Seite meist von selbst, sonst `http://192.168.4.1`.

Im Browser: Bestenliste, alle Konten mit Statistik, Namen ändern, Kontostand setzen oder Chips dazugeben, anmelden, Statistik zurücksetzen, Konto löschen, Startguthaben und Nachschub einstellen. Das WLAN bleibt nach einem Neustart so, wie man es zuletzt eingestellt hat.

## Testbefehle über USB (115200 Baud)

| Befehl | was passiert |
|---|---|
| `k 500` | Kontostand des angemeldeten Kontos auf 500 |
| `c 04A1B2C3` | tut so, als läge diese Karte auf dem Leser |
| `loeschen` | löscht alle Kartenkonten, der Gast bleibt |
| `t 160 120` | tippt kurz an diese Stelle |
| `s` / `p` | Bildschirmfoto (siehe `tools/screenshot.py`) |
| `m` | Touch-Rohwerte und die letzten Tipper |

## Simulator am PC

`sim/` rechnet die echten Bildschirme mit LVGL auf dem PC, ohne Board. Braucht `gcc`/`g++` (z. B. WinLibs) und einmal vorher `pio run`, damit LVGL heruntergeladen ist.

```
python sim/build.py run sim/rand.txt bilder
```

Das Skript `sim/rand.txt` tippt sich durch alle Bildschirme, spielt jedes Spiel einmal, legt eine Karte auf und speichert Bilder nach `bilder/`. `edges 12` meldet jeden Knopf, der näher als 12 px am Rand liegt.
