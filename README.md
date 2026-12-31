<div align="center">

<img src="resources/HikView-PC.svg" width="96" alt="Programmsymbol">

# HikView-PC

**Reiner Betrachter für Hikvision-Kameras und -Rekorder unter Windows**

![Windows 10 und 11](https://img.shields.io/badge/Windows-10%20%7C%2011-0078d4)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599c)
![Qt 6](https://img.shields.io/badge/Qt-6-41cd52)
![libVLC 3](https://img.shields.io/badge/libVLC-3-ff8800)
[![Lizenz: MIT](https://img.shields.io/badge/Lizenz-MIT-d3202b)](LICENSE)

🇩🇪 Deutsch · [🇬🇧 English](README.en.md)

</div>

![Livebild mit neun Kameras im hellen Design](docs/live.png)

> [!IMPORTANT]
> HikView-PC ändert **keine** Einstellungen an Kameras oder Rekordern. Es kann schwenkbare
> Kameras bewegen, solange du die Steuerung bedienst, sonst schaut es nur zu.

> [!NOTE]
> 🤖 Diese Software wurde mit KI erzeugt (Claude von Anthropic).

## ✨ Funktionen

- 🔍 **Geräte finden** im Netz per SADP und ONVIF, oder mit der IP-Adresse eintragen und benennen
- 🎥 **Livebild** mit bis zu 16 Kameras, frei belegbar per Drag & Drop
- 🕹️ **PTZ**: schwenkbare Kameras drehen, neigen und zoomen, scharf stellen, Presets aufrufen
- 🏃 **Bewegung** im Livebild markieren, abschaltbar
- 🎬 **Szenen** als Reiter speichern und automatisch nacheinander zeigen
- ⏪ **Wiedergabe** vom Rekorder, bis zu neun Kameras nach einer gemeinsamen Uhr
- 🔎 **Bild vergrößern** mit dem Mausrad, live und bei der Wiedergabe
- 🎞️ **Einzelbild und Zeitlupe** bei der Wiedergabe, vor und zurück
- 💾 **Export** eines Zeitraums als MP4, das Bild ohne Qualitätsverlust
- 🔒 **Sperren**: nur zusehen, Änderungen nur mit Passwort
- 🎨 **Hell oder dunkel** mit eigener Akzentfarbe
- 🌍 **Deutsch und Englisch**
- ⌨️ **Maus und Tastatur**: alles Wichtige geht mit beiden
- 📊 **Auslastung** von CPU, GPU und RAM immer im Blick

## 📸 Bilder

![Wiedergabe von vier Kameras mit Zeitleiste und Export im dunklen Design](docs/playback.png)

<div align="center">

<img src="docs/settings.png" width="420" alt="Einstellungen mit Design, Akzentfarbe und Sprache">

</div>

Die Kamerabilder sind gezeichnete Beispiele.

## 🚀 Erste Schritte

1. **Suchen** anklicken. Gefundene Geräte erscheinen unter „Im Netz gefunden“.
2. Das Gerät doppelt anklicken und anmelden. Es steht dann unter „Meine Geräte“.
3. Kameras aus der Liste in das Raster ziehen. Fertig.

Beim nächsten Start ist alles wieder da. Kameras, deren Passwort gespeichert ist, starten von selbst.

> [!TIP]
> Empfohlen ist ein eigenes Benutzerkonto auf dem Gerät, das nur Live-Ansicht und Wiedergabe darf.

> [!WARNING]
> Die Stream-Verschlüsselung muss am Gerät ausgeschaltet sein, sonst bleibt das Bild schwarz.

## 📖 Benutzung

<details>
<summary><b>🔍 Geräte hinzufügen</b></summary>

Von selbst sucht das Programm nicht. Hat ein Gerät eine neue IP-Adresse bekommen, genügt einmal
„Suchen“. Findet die Suche nichts, blockiert meist die Windows-Firewall die Antworten. Über
„Hinzufügen“ lässt sich ein Gerät auch mit IP-Adresse und Ports eintragen.

Darf das Benutzerkonto die Kanalliste eines Rekorders nicht lesen, erscheint nur Kanal 1. Die
Anzahl der Kanäle lässt sich dann per Rechtsklick auf das Gerät festlegen.

Leitet ein Gerät auf HTTPS um, folgt das Programm von allein. Nimmt es gar kein HTTP mehr an, hilft
der Haken „Anmeldung über HTTPS“ oder eine Adresse mit `https://`. Beim ersten Mal zeigt das Programm
den Fingerabdruck des Zertifikats und fragt, ob es dem Gerät vertrauen soll. Ändert sich das Zertifikat
später, warnt es und sendet keine Anmeldedaten. Das Videobild kommt weiterhin unverschlüsselt per RTSP.

</details>

<details>
<summary><b>🎥 Kameras auf die Felder verteilen</b></summary>

- Kamera aus der Liste auf ein Feld ziehen. Zieht man ein Feld auf ein anderes, tauschen sie.
- Rechtsklick auf ein Feld, „Kamera wählen“.
- Feld anklicken, dann die Kamera in der Liste doppelt anklicken.
- Rechtsklick auf ein Gerät, „Alle Kanäle ins Raster“.

Kleine Felder zeigen den Substream, große den Hauptstream. Neben dem Kameranamen steht, welcher
läuft: **LQ** (Substream) oder **HQ** (Hauptstream). Zu hören ist nur das gewählte Feld.

Das Mausrad vergrößert einen Teil des Bildes bis zum Achtfachen, Ziehen verschiebt ihn. Das geht in jedem
Feld, live und bei der Wiedergabe, und bewegt die Kamera nicht. Mehr Einzelheiten zeigt dabei der
Hauptstream. In der Pause hat das Standbild nur die Auflösung des Bildschirms; mit <kbd>,</kbd> oder
<kbd>.</kbd> kommt das Einzelbild in voller Auflösung. Szenen wechseln währenddessen nicht automatisch.

Screenshots landen im Ordner „Bilder\HikView-PC“. Live kommt das Bild in voller Auflösung von der
Kamera, bei der Wiedergabe ist es so groß wie auf dem Bildschirm. Ist das
Bild vergrößert, zeigt der Screenshot bei der Wiedergabe den Ausschnitt, live das ganze Bild.

</details>

<details>
<summary><b>🎬 Szenen</b></summary>

Eine Szene ist ein Raster mit seinen Kameras. Die Reiter über dem Raster wechseln zwischen den
Szenen, „+“ legt eine neue an. Doppelklick benennt um, Ziehen ändert die Reihenfolge, Rechtsklick
bietet Duplizieren und Löschen.

Mit dem Haken „Automatisch wechseln“ laufen alle Szenen nacheinander, jede so viele Sekunden wie
daneben eingestellt (5 bis 3600), auch im Vollbild. Der Wechsel wartet, solange eine einzelne Kamera
groß gezeigt wird oder ein Menü oder Dialog offen ist.

Die Kameras der übrigen Szenen bleiben im Hintergrund verbunden, damit der Wechsel ohne Wartezeit
geht. Das gilt für insgesamt bis zu 32 Streams und kostet Netzlast, Rechenleistung und rund 55 MB
Arbeitsspeicher pro Stream. Abschalten lässt es sich in den Einstellungen.

</details>

<details>
<summary><b>⏪ Wiedergabe</b></summary>

„Wiedergabe“ oben in der Leiste zeigt die Aufzeichnungen der gewählten Kamera, „Live“ führt zurück.
Eine andere Kamera wird in der Liste doppelt angeklickt. Beim Wechsel von Kamera oder Tag bleibt die
Uhrzeit gleich.

Die Zeitleiste zeigt einen Tag: Blau sind durchgehende Aufnahmen, Orange solche durch Bewegung oder
Alarm. Ein Klick springt an die Stelle, das Mausrad vergrößert, Ziehen verschiebt den Ausschnitt.
Lücken werden übersprungen. Alle Zeiten sind die der Uhr des Rekorders.

Die Uhrzeit unten rechts lässt sich anklicken und überschreiben, zum Beispiel mit `14:35`, `14:35:20` oder
kurz `1435`. <kbd>Enter</kbd> springt am gewählten Tag dorthin, <kbd>Esc</kbd> bricht ab.

Mit 2×2 und 3×3 laufen mehrere Kameras nebeneinander nach einer gemeinsamen Uhr. Neue Felder werden
mit den Kameras des Livebilds gefüllt; belegt und getauscht wird wie dort. Kräftig zeigt die
Zeitleiste die Aufnahmen des gewählten Felds, blass die der übrigen. Die Bilder können um etwa eine
Sekunde gegeneinander versetzt sein.

Mit <kbd>,</kbd> und <kbd>.</kbd> geht es Bild für Bild zurück und vor. Beim ersten Mal lädt das
Programm die Bilder rund um die Stelle, danach geht es ohne Wartezeit. Die Einzelbilder haben die volle
Auflösung, auch vergrößert und im Screenshot. Bei mehreren Kameras gilt das für das gewählte Feld, die
übrigen bleiben stehen. Zeitlupe gibt es mit ½× und ¼×, ohne Ton.

Das Benutzerkonto braucht am Gerät das Recht zur Wiedergabe. Beim schnellen Abspielen (2×, 4×, 8×)
schickt der Rekorder alle Bilder entsprechend schneller, das braucht mehr Netzwerk; Ton gibt es dabei
nicht. Kann der Rekorder das nicht, bleibt es bei normaler Geschwindigkeit. Ist „Kameras aller Szenen verbunden halten“ aus, werden die Livebilder währenddessen getrennt.

</details>

<details>
<summary><b>💾 Export</b></summary>

„Export“ blendet einen Zeitraum ein. Anfang und Ende lassen sich eintippen, in der Zeitleiste ziehen
oder mit <kbd>I</kbd> und <kbd>O</kbd> auf die aktuelle Stelle setzen. Gespeichert wird die Kamera des
gewählten Felds als MP4, das Bild unverändert, der Ton umgewandelt.

Der Dateiname besteht aus Kameraname, Datum und Zeitraum nach ISO 8601, mit Bindestrichen statt der in
Windows verbotenen Doppelpunkte: `Einfahrt 2026-12-29T17-54-35--17-55-35.mp4`. Liegt eine Lücke im
Zeitraum, entsteht für jeden Teil eine Datei.

Das Programm lädt den Zeitraum so schnell herunter, wie Netz und Rekorder es zulassen. Bietet der
Rekorder das nicht an, wird in normaler Geschwindigkeit aufgezeichnet; der Export dauert dann so lange
wie der Zeitraum. Welcher Weg läuft, steht unten links. Mehrere Exporte werden nacheinander erledigt.
Manche Rekorder geben nur ganze Dateien heraus. Dann wird alles außerhalb des Zeitraums gleich beim
Empfang verworfen; liegt er weit hinten in einer großen Datei, dauert es bis zum Fortschritt etwas.
Während des Downloads wird vorübergehend etwa der doppelte Platz auf der Festplatte gebraucht.

</details>

<details>
<summary><b>🕹️ PTZ</b></summary>

Lässt sich die gewählte Kamera schwenken oder zoomen, erscheint die Steuerung unten links über der
Auslastung, sobald das Livebild läuft. Die Kamera bewegt sich, solange die Schaltfläche oder Taste
gedrückt ist. Die Tasten gelten, wenn das Raster den Fokus hat, auch im Vollbild. Das Benutzerkonto
braucht auf dem Gerät das Recht zur PTZ-Steuerung.

Beim Fokus stellt <kbd>+</kbd> auf die Ferne und <kbd>−</kbd> auf die Nähe scharf. Der
Fokusmodus der Kamera ist eine Einstellung und bleibt, wie er ist: Steht er auf automatisch, kann die
Kamera den Fokus danach wieder selbst verstellen.

Darunter stehen die Presets, also die in der Kamera gespeicherten Positionen. Ein Klick fährt die Kamera
dorthin. Mit <kbd>P</kbd> erscheinen sie als Liste, auch im Vollbild. Das Programm ruft Presets nur auf,
es kann sie weder anlegen noch ändern oder löschen. Die Nummern 33 bis 49 und 90 bis 105 fehlen
absichtlich: Hikvision benutzt sie für Befehle wie den Neustart der Kamera.

Manche Rekorder melden alle Presets als eingerichtet. Dann zeigt das Programm nur die mit eigenem Namen,
„Alle anzeigen“ holt die übrigen dazu.

Manche Rekorder melden auch feste Kameras als schwenkbar. Dann lässt sich die Steuerung in den
Einstellungen ausblenden.

</details>

<details>
<summary><b>🏃 Bewegung im Livebild</b></summary>

Meldet eine Kamera Bewegung, bekommt ihr Feld im Raster einen orangen Rand und den Hinweis „Bewegung“. Beides
verschwindet etwa fünf Sekunden nach der letzten Meldung. Auch das Überschreiten einer Linie oder das Betreten
eines Bereichs zählt. Eine groß gezeigte Kamera hat keinen Rand und wird deshalb nicht markiert.

Das Programm hört dafür nur zu, bei Kameras am Rekorder über den Rekorder. Damit etwas ankommt, muss auf dem
Gerät die Bewegungserkennung eingeschaltet und bei den Aktionen „Überwachungszentrale benachrichtigen“ gewählt
sein, und das Benutzerkonto braucht das Recht, Alarme zu empfangen. Beides stellt nur die Weboberfläche des
Geräts ein, dieses Programm ändert daran nichts. Abschalten lässt sich die Markierung in den Einstellungen.

</details>

<details>
<summary><b>⚙️ Einstellungen</b></summary>

- Design: wie Windows, hell oder dunkel
- Akzentfarbe: acht zur Auswahl oder eine eigene
- Sprache: wie Windows, Deutsch oder Englisch (gilt ab dem nächsten Start)
- Im Vollbild starten
- Geräteliste anzeigen
- Steuerung für schwenkbare Kameras anzeigen
- Bewegung im Livebild markieren
- Szenen automatisch wechseln
- Bildschirm anlassen, solange Video zu sehen ist
- Kameras aller Szenen verbunden halten

Größe und Platz des Fensters und die Breite der Geräteliste merkt sich das Programm beim Beenden. Es läuft
nur einmal: Ein zweiter Start holt das vorhandene Fenster nach vorne.

**Sichern …** speichert Geräte, Szenen und Einstellungen in einer Datei, **Wiederherstellen …** übernimmt sie,
auch auf einem anderen PC. Dabei wird alles Bisherige ersetzt und das Programm startet neu. Passwörter sind
nur enthalten, wenn beim Sichern ein Kennwort vergeben wird.

**Sperren …** lässt nur noch zusehen, auch nach einem Neustart. Livebilder, Szenenwechsel, Vollbild,
Vergrößern, Ton, Screenshots und die Wiedergabe mit Export gehen weiter. Die Leiste links erscheint nur
bei der Wiedergabe, um Kameras auszuwählen. PTZ-Steuerung, Raster und Belegung im Livebild, Geräte und Szenen
bearbeiten und Einstellungen sind weg, bis über das Schloss oben rechts oder
<kbd>Strg</kbd>+<kbd>,</kbd> das Passwort eingegeben wird. Beim nächsten Sperren gilt es weiter, wenn das Feld
leer bleibt. Das schützt vor Versehen und neugierigen Händen, nicht vor jemandem, der die Dateien des
Programms ändern kann. Ist das Passwort vergessen, das Programm beenden und in `settings.ini` die Zeile
`locked=true` löschen.

Unten steht, ob es eine neue Version gibt. Danach sieht das Programm nur, wenn die Einstellungen geöffnet
werden: Es fragt GitHub nach der neuesten Version und sendet dabei nichts über Geräte oder Einstellungen.
Heruntergeladen wird nichts, der Link führt zur Seite der Version.

</details>

<details>
<summary><b>📊 Auslastung</b></summary>

Unten links steht, was das Programm gerade braucht: CPU, GPU, RAM und die Zahl der Streams mit Bild.
„16 + 3“ heißt 16 sichtbare und 3 im Hintergrund. Die Werte des ganzen PCs erscheinen, wenn die Maus
darauf zeigt. CPU und GPU sind wie im Task-Manager auf den ganzen Prozessor bezogen.

</details>

## ⌨️ Bedienung

| Aktion | Maus | Tastatur |
| --- | --- | --- |
| Geräte suchen | Schaltfläche | <kbd>Strg</kbd>+<kbd>F</kbd> |
| Gerät hinzufügen | Schaltfläche | <kbd>Strg</kbd>+<kbd>N</kbd> |
| Geräteliste ein- und ausblenden | Schaltfläche | <kbd>G</kbd> |
| Gerät oder Kamera öffnen | Doppelklick in der Liste | Pfeiltasten, <kbd>Enter</kbd> |
| Name, IP-Adresse und Ports eines Geräts ändern | Rechtsklick aufs Gerät | <kbd>F2</kbd> |
| Gerät entfernen, andere Anmeldedaten | Rechtsklick aufs Gerät | <kbd>Menü</kbd> |
| Einstellungen | Schaltfläche | <kbd>Strg</kbd>+<kbd>,</kbd> |
| Vollbild | Schaltfläche | <kbd>F</kbd> oder <kbd>F11</kbd>, zurück mit <kbd>Esc</kbd> |
| Live und Wiedergabe | Schaltflächen | <kbd>L</kbd> und <kbd>W</kbd> |

### 🎥 Livebild

| Aktion | Maus | Tastatur |
| --- | --- | --- |
| Raster 1×1, 2×2, 3×3, 4×4, 1+7, 1+5 | Schaltflächen | <kbd>Strg</kbd>+<kbd>1</kbd> bis <kbd>6</kbd> |
| Szene wechseln | Reiter | <kbd>Strg</kbd>+<kbd>Bild↑</kbd>/<kbd>Bild↓</kbd> oder <kbd>Strg</kbd>+<kbd>Tab</kbd> |
| Szenen automatisch wechseln | Haken | <kbd>A</kbd> |
| Feld wählen | Klick | Pfeiltasten |
| Feld als Vollbild und zurück | Doppelklick | <kbd>Enter</kbd>, <kbd>Esc</kbd> |
| Feld leeren | Rechtsklick | <kbd>Entf</kbd> |
| Vorherige oder nächste Kamera im Feld | Schaltflächen | <kbd>Bild↑</kbd>, <kbd>Bild↓</kbd> |
| Kanal eines Rekorders | Doppelklick in der Liste | Ziffern, auch zweistellig |
| Substream an/aus | Schaltfläche | <kbd>S</kbd> |
| Ton an/aus | Schaltfläche | <kbd>M</kbd> |
| Kamera schwenken und neigen | Pfeile unten links gedrückt halten | <kbd>Umschalt</kbd>+Pfeiltasten halten |
| Zoom der Kamera | <kbd>+</kbd> und <kbd>−</kbd> unten links | <kbd>+</kbd> und <kbd>−</kbd> halten |
| Fokus | <kbd>+</kbd> und <kbd>−</kbd> unten links | <kbd>Strg</kbd>+<kbd>+</kbd> und <kbd>Strg</kbd>+<kbd>−</kbd> halten |
| Preset aufrufen | Klick unten links | <kbd>P</kbd>, Pfeiltasten, <kbd>Enter</kbd> |
| Bild vergrößern, Ausschnitt verschieben | Mausrad, Ziehen | <kbd>Alt</kbd>+<kbd>+</kbd>/<kbd>−</kbd>, <kbd>Alt</kbd>+Pfeiltasten |
| Wieder das ganze Bild | Mausrad zurück | <kbd>Alt</kbd>+<kbd>0</kbd> |
| Screenshot der gewählten Kamera | Schaltfläche oder Rechtsklick aufs Feld | <kbd>B</kbd> |
| Screenshot aller sichtbaren Kameras | Schaltfläche oder Rechtsklick aufs Feld | <kbd>Umschalt</kbd>+<kbd>B</kbd> |
| Neu verbinden | Rechtsklick aufs Feld | <kbd>F5</kbd> |

### ⏪ Wiedergabe

| Aktion | Maus | Tastatur |
| --- | --- | --- |
| Abspielen und Pause | Schaltfläche | <kbd>Leertaste</kbd> |
| 10 Sekunden vor und zurück | Schaltflächen | <kbd>←</kbd> <kbd>→</kbd>, mit <kbd>Umschalt</kbd> eine Minute |
| Ein Bild zurück und vor | Schaltflächen | <kbd>,</kbd> und <kbd>.</kbd> |
| Geschwindigkeit, auch Zeitlupe | Auswahl | <kbd>+</kbd> und <kbd>−</kbd> |
| Zu einer Uhrzeit springen | Klick auf die Uhrzeit | <kbd>T</kbd>, Uhrzeit, <kbd>Enter</kbd> |
| Tag wechseln | Schaltflächen, Kalender | <kbd>Strg</kbd>+<kbd>←</kbd>/<kbd>→</kbd> |
| Feld wählen | Klick | <kbd>Tab</kbd> |
| Bild vergrößern | Mausrad, Ziehen | wie beim Livebild |
| Export, Anfang, Ende | Schaltfläche | <kbd>E</kbd>, <kbd>I</kbd>, <kbd>O</kbd> |

## 🔐 Gespeicherte Daten

Alles liegt in `%LOCALAPPDATA%\HikView-PC`:

| Datei | Inhalt |
| --- | --- |
| `devices.json` | Geräte |
| `grid.json` | Szenen |
| `settings.ini` | Einstellungen |

Das Passwort wird nur gespeichert, wenn „Passwort speichern“ angekreuzt ist. Es ist mit Windows DPAPI
verschlüsselt und nur mit demselben Windows-Benutzerkonto auf demselben PC lesbar.

In einer Sicherung sind Passwörter mit dem gewählten Kennwort verschlüsselt (AES-256-GCM, Schlüssel aus
PBKDF2). Adressen, Benutzernamen und Szenen stehen darin im Klartext. Nach dem Wiederherstellen liegen die
vorherigen Dateien mit der Endung `.previous` daneben.

## 🛠️ Selbst bauen

Benötigt werden Qt 6.10 (MinGW 64-bit) mit MinGW 13.1 und Ninja unter `C:\Qt` sowie CMake ab 3.25.
Andere Pfade lassen sich in einer eigenen `CMakeUserPresets.json` setzen. libVLC wird beim ersten
Konfigurieren automatisch heruntergeladen (rund 100 MB).

```powershell
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Das Programm liegt danach unter `build\release\bin\HikViewPC.exe`.

<details>
<summary><b>📦 Release erstellen</b></summary>

1. Version in `CMakeLists.txt` anpassen und in beiden Changelogs einen Abschnitt dafür anlegen.
2. `release.cmd` doppelt anklicken. Es baut, testet und packt alles nach `build\dist\<Version>`.
3. Auf GitHub ein Release anlegen und die beiden ZIPs und `SHA256SUMS.txt` aus diesem
   Ordner anhängen. Der Text für die Beschreibung steht in `RELEASE_NOTES.md`.

Hochgeladen wird nichts von selbst.

</details>

<details>
<summary><b>🌍 Übersetzen</b></summary>

Die Texte im Quellcode sind deutsch, die englischen stehen in `translations/hikview_en.ts`. Nach
Änderungen am Quellcode bringt dieser Befehl die Datei auf den neuen Stand, danach lässt sie sich mit
Qt Linguist bearbeiten:

```powershell
cmake --build --preset debug --target update_translations
```

</details>

<details>
<summary><b>🐞 Fehlersuche</b></summary>

Rohdaten ausgeben: `QT_LOGGING_RULES=hikview.*.debug=true`. Sie enthalten Adressen und Seriennummern,
aber keine Passwörter.

</details>

## 📝 Änderungen

Was in welcher Version dazukam, steht im [Changelog](CHANGELOG.md).

## 📄 Lizenz

[MIT](LICENSE). Für Qt, libVLC und weitere Bibliotheken siehe
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Dieses Projekt steht in keiner Verbindung zu Hikvision.
