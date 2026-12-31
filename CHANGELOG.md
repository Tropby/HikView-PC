# Änderungen

🇩🇪 Deutsch · [🇬🇧 English](CHANGELOG.en.md)

Aufbau nach [Keep a Changelog](https://keepachangelog.com/de/1.1.0/), Versionsnummern nach
[Semantic Versioning](https://semver.org/lang/de/).

## [Unveröffentlicht]

## [0.14.0] – 2026-12-31

### Neu

- Ansicht 1+5: eine große und fünf kleine Kameras, auch mit <kbd>Strg</kbd>+<kbd>6</kbd>.

### Behoben

- Die Vorschau in der Taskleiste zeigt das ganze Fenster statt einer einzelnen Kamera.
- Lange Kameranamen verdrängen keine Schaltflächen mehr aus der oberen Leiste.

## [0.13.0] – 2026-12-31

### Neu

- Die Einstellungen zeigen, ob es eine neue Version gibt. Beim Programmstart wird nicht danach gesucht.
- Geräte, Szenen und Einstellungen in einer Datei sichern und wiederherstellen, auch auf einem anderen PC.
  Passwörter kommen verschlüsselt mit, wenn dafür ein Kennwort vergeben wird.
- Bei der Wiedergabe eine Uhrzeit eintippen und dorthin springen: Uhrzeit unten rechts anklicken oder
  <kbd>T</kbd> drücken.
- Programm sperren: Danach lässt sich nur noch zusehen, Änderungen gehen erst nach Eingabe eines Passworts.
- Kameras, die Bewegung melden, werden im Livebild markiert (noch nicht mit echten Geräten erprobt).
  Das lässt sich in den Einstellungen abschalten.
- Fenstergröße, Platz und Breite der Geräteliste bleiben beim nächsten Start erhalten.
- Ein zweiter Start öffnet kein weiteres Fenster, sondern holt das vorhandene nach vorne.
- Der Bildschirm bleibt an, solange Video zu sehen ist. Das lässt sich in den Einstellungen abschalten.
- Im Vollbild verschwindet der Mauszeiger nach drei Sekunden ohne Bewegung.
- Die Dateieigenschaften von `HikViewPC.exe` enthalten Version, Produktname und Copyright.

### Behoben

- Das Programm konnte beim Beenden abstürzen, wenn noch Video lief.

## [0.12.0] – 2026-12-30

### Neu

- Aufnahmen Bild für Bild ansehen, vor und zurück, mit <kbd>,</kbd> und <kbd>.</kbd>. Die Einzelbilder haben
  die volle Auflösung, auch vergrößert und im Screenshot.
- Zeitlupe mit ½× und ¼×, ohne Ton.
- Bild vergrößern mit dem Mausrad oder <kbd>Alt</kbd>+<kbd>+</kbd>, live und bei der Wiedergabe. Ziehen oder
  <kbd>Alt</kbd>+Pfeiltasten verschieben den Ausschnitt. Die Kamera bewegt sich dabei nicht.
- Geräte, die HTTPS verlangen. Das Zertifikat wird einmal bestätigt; ändert es sich später, warnt das
  Programm und sendet keine Anmeldedaten.

### Behoben

- Die Pfeile zum Blättern bei vielen Szenen sind jetzt zu erkennen.

## [0.11.0] – 2026-12-30

### Neu

- Screenshots der gewählten Kamera mit <kbd>B</kbd> oder aller sichtbaren mit <kbd>Umschalt</kbd>+<kbd>B</kbd>,
  live und bei der Wiedergabe. Sie landen im Ordner „Bilder\HikView-PC“.

### Behoben

- Schnelles Abspielen von Aufnahmen (2×, 4× und 8×) funktioniert jetzt, ohne Ton. Bisher wurde das
  Tempo beim Rekorder nie angefordert.
- Schneller Export auch bei Rekordern, die nur ganze Dateien herausgeben. Bisher wurde dort in normaler
  Geschwindigkeit aufgezeichnet.
- Die Zeit der Wiedergabe bleibt am Anfang nicht mehr für drei Sekunden stehen.
- Ein maximiertes Fenster springt beim Verlassen des Vollbilds nicht mehr kurz auf die normale Größe.

## [0.10.0] – 2026-12-30

### Neu

- IP-Adresse und Ports eines Geräts lassen sich ändern, zusammen mit dem Namen unter „Bearbeiten …“
  (<kbd>F2</kbd>). Seine Kameras bleiben in allen Szenen an ihrem Platz.

## [0.9.0] – 2026-12-30

### Neu

- Fokus der Kamera neben dem Zoom, mit <kbd>+</kbd> und <kbd>−</kbd>
- Presets der Kamera unter der PTZ-Steuerung, aufrufbar per Klick oder mit <kbd>P</kbd>. Presets, hinter
  denen Hikvision Befehle wie einen Neustart versteckt, werden nicht angeboten.

## [0.8.0] – 2026-12-29

### Neu

- PTZ-Steuerung mit Zoom unten links für Kameras, die das unterstützen, auch über den Rekorder und mit
  der Tastatur. In den Einstellungen lässt sie sich ausblenden.
- Geräte lassen sich benennen, beim Hinzufügen oder später mit <kbd>F2</kbd>. Der Name gilt nur in
  HikView-PC, am Gerät ändert sich nichts.

## [0.7.0] – 2026-12-29

### Neu

- Schneller Export: Der Zeitraum wird vom Rekorder heruntergeladen. Bietet der Rekorder das nicht an,
  wird er wie bisher in normaler Geschwindigkeit aufgezeichnet.
- Akzentfarbe wählbar
- Oberfläche und README auf Englisch, Sprache in den Einstellungen wählbar
- `release.cmd` erstellt ein fertiges Release mit Lizenztexten und Quellcode der Bibliotheken

### Behoben

- Die CPU-Anzeige zeigte vereinzelt unsinnige Werte

## [0.6.0] – 2026-12-29

### Neu

- Wiedergabe von bis zu neun Kameras nebeneinander nach einer gemeinsamen Uhr
- Export eines Zeitraums als MP4, Dateiname aus Kameraname und Zeitraum nach ISO 8601

## [0.5.0] – 2026-12-29

### Neu

- Wiedergabe der Aufzeichnungen einer Kamera mit Zeitleiste

## [0.4.0] – 2026-12-29

### Neu

- Anzeige von CPU, GPU, RAM und Zahl der Streams

## [0.3.0] – 2026-12-29

### Neu

- Szenenwechsel ohne Wartezeit, weil die Kameras verbunden bleiben
- Anzeige LQ oder HQ neben dem Kameranamen
- Programmsymbol

### Geändert

- Beim Start wird nicht mehr automatisch nach Geräten gesucht

## [0.2.0] – 2026-12-29

### Neu

- Szenen mit automatischem Wechsel
- Dunkles Design
- Einstellungen, darunter der Start im Vollbild

## [0.1.0] – 2026-12-29

### Neu

- Livebild in einem frei belegbaren Raster mit bis zu 16 Kameras
- Gerätesuche per SADP und ONVIF
- Geräte und Anmeldedaten dauerhaft speichern, Passwörter verschlüsselt
- Bedienung mit Maus und Tastatur
