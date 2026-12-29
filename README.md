# HikView-PC

Reiner Betrachter für Hikvision-Kameras und -NVRs unter Windows, geschrieben in C++ mit
Qt 6 und libVLC. Die Software ändert **keine** Einstellungen an Kameras oder NVRs.

## Stand

Hikvision-Geräte lassen sich im Netz suchen, dauerhaft hinzufügen und in einem frei belegbaren
Raster mit bis zu 16 Kameras ansehen. Mehrere Raster lassen sich als Szenen speichern und
automatisch nacheinander zeigen. PTZ-Steuerung und Aufnahmen gibt es nicht.

## Bauen

Benötigt werden Qt 6.10 (MinGW 64-bit) mit MinGW 13.1 und Ninja unter `C:\Qt` sowie
CMake ab 3.25. Andere Pfade lassen sich in einer eigenen `CMakeUserPresets.json` setzen.
libVLC wird beim ersten Konfigurieren automatisch heruntergeladen (rund 100 MB).

```powershell
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Das Programm liegt danach unter `build\debug\bin\HikViewPC.exe`.

## Benutzung

### Geräte hinzufügen

„Suchen“ findet Geräte per SADP und ONVIF und zeigt sie unter „Im Netz gefunden“. Von selbst sucht
das Programm nicht. Hat ein Gerät eine neue IP-Adresse bekommen, genügt einmal „Suchen“.

Doppelklick und Anmeldung fügen ein Gerät zu „Meine Geräte“ hinzu. Findet die Suche
nichts, blockiert meist die Windows-Firewall die Antworten. Über „Hinzufügen“ lässt sich ein Gerät
auch mit IP-Adresse und Ports eintragen.

Darf das Benutzerkonto die Kanalliste eines Rekorders nicht lesen, erscheint nur Kanal 1. Die
Anzahl der Kanäle lässt sich dann per Rechtsklick auf das Gerät festlegen.

„Meine Geräte“ und alle Szenen sind beim nächsten Start wieder da. Kameras, deren
Passwort gespeichert ist, starten dann von selbst.

### Kameras auf die Felder verteilen

- Kamera aus der Liste auf ein Feld ziehen. Zieht man ein Feld auf ein anderes, tauschen sie.
- Rechtsklick auf ein Feld, „Kamera wählen“.
- Feld anklicken, dann die Kamera in der Liste doppelt anklicken.
- Rechtsklick auf ein Gerät, „Alle Kanäle ins Raster“.

Kleine Felder zeigen den Substream, große den Hauptstream. Neben dem Kameranamen steht,
welcher läuft: LQ (Substream) oder HQ (Hauptstream). Zu hören ist nur das gewählte Feld.

### Szenen

Eine Szene ist ein Raster mit seinen Kameras. Die Reiter über dem Raster wechseln zwischen den
Szenen, „+“ legt eine neue an. Doppelklick benennt um, Ziehen ändert die Reihenfolge, Rechtsklick
bietet Duplizieren und Löschen.

Mit dem Haken „Automatisch wechseln“ laufen alle Szenen nacheinander, jede so viele Sekunden wie
daneben eingestellt (5 bis 3600), auch im Vollbild. Der Wechsel wartet, solange eine einzelne Kamera
groß gezeigt wird oder ein Menü oder Dialog offen ist.

Die Kameras der übrigen Szenen bleiben im Hintergrund verbunden, damit der Wechsel ohne Wartezeit
geht. Das gilt für insgesamt bis zu 32 Streams und kostet Netzlast, Rechenleistung und rund 55 MB
Arbeitsspeicher pro Stream. Abschalten lässt es sich in den Einstellungen.

### Einstellungen

- Design: wie Windows, hell oder dunkel
- Im Vollbild starten
- Geräteliste anzeigen
- Szenen automatisch wechseln
- Kameras aller Szenen verbunden halten

### Auslastung

Unten links steht, was das Programm gerade braucht: CPU, GPU, RAM und die Zahl der Streams mit Bild.
„16 + 3“ heißt 16 sichtbare und 3 im Hintergrund. Die Werte des ganzen PCs erscheinen, wenn die Maus
darauf zeigt. CPU und GPU sind wie im Task-Manager auf den ganzen Prozessor bezogen.

### Bedienung

| Aktion | Maus | Tastatur |
|---|---|---|
| Geräte suchen | Schaltfläche | Strg+F |
| Gerät hinzufügen | Schaltfläche | Strg+N |
| Geräteliste ein- und ausblenden | Schaltfläche | G |
| Szene wechseln | Reiter | Strg+Bild↑, Strg+Bild↓ oder Strg+Tab |
| Szenen automatisch wechseln | Haken | A |
| Gerät oder Kamera öffnen | Doppelklick in der Liste | Pfeiltasten, Enter |
| Raster wählen (1×1, 2×2, 3×3, 4×4, 1+7) | Schaltflächen | Strg+1 bis Strg+5 |
| Feld wählen | Klick | Pfeiltasten |
| Feld als Vollbild und zurück | Doppelklick | Enter, Esc |
| Feld leeren | Rechtsklick | Entf |
| Vorherige oder nächste Kamera im Feld | Schaltflächen | Bild↑, Bild↓ |
| Kanal eines Rekorders | Doppelklick in der Liste | Ziffern, auch zweistellig |
| Substream an/aus | Schaltfläche | S |
| Ton an/aus | Schaltfläche | M |
| Neu verbinden | Rechtsklick aufs Feld | F5 |
| Vollbild | Schaltfläche | F oder F11, Esc zurück |
| Einstellungen | Schaltfläche | Strg+Komma |
| Gerät entfernen, andere Anmeldedaten | Rechtsklick aufs Gerät | Menütaste |

### Gespeicherte Daten

Alles liegt in `%LOCALAPPDATA%\HikView-PC`: Geräte in `devices.json`, die
Szenen in `grid.json`, die Einstellungen in `settings.ini`.
Das Passwort wird nur gespeichert, wenn „Passwort speichern“ angekreuzt ist. Es ist mit Windows
DPAPI verschlüsselt und nur mit demselben Windows-Benutzerkonto auf demselben PC lesbar.

### Fehlersuche

Rohdaten ausgeben: `QT_LOGGING_RULES=hikview.*.debug=true`. Sie enthalten Seriennummern, aber
keine Passwörter.

### Hinweise zum Gerät

Empfohlen ist ein eigenes Benutzerkonto auf dem Gerät, das nur die Live-Ansicht darf.
Die Stream-Verschlüsselung muss am Gerät ausgeschaltet sein.

## Lizenz

MIT, siehe `LICENSE`. Für Qt und libVLC siehe `THIRD_PARTY_NOTICES.md`.

Dieses Projekt steht in keiner Verbindung zu Hikvision.
