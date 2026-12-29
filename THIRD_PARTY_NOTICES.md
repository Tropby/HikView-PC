# Bibliotheken von Drittanbietern

Der Quellcode von HikView-PC steht unter der MIT-Lizenz (siehe `LICENSE`).
Die folgenden Bibliotheken werden unverändert und als separate DLLs verwendet.
Für sie gelten ihre eigenen Lizenzen.

| Bibliothek | Version | Lizenz | Quellcode |
|---|---|---|---|
| Qt (Core, Gui, Widgets, Network) | 6.10.0 | LGPL-3.0 | https://download.qt.io/archive/qt/ |
| libVLC | 3.0.24 | LGPL-2.1-or-later | https://code.videolan.org/videolan/vlc |
| LIVE555 (im Plugin `liblive555_plugin.dll`) | im libVLC-Paket | LGPL | http://www.live555.com/liveMedia/ |
| FFmpeg (im Plugin `libavcodec_plugin.dll`) | im libVLC-Paket | LGPL-2.1-or-later | https://ffmpeg.org/ |

Aus dem libVLC-Paket werden nur die in `cmake/LibVLC.cmake` aufgeführten Plugins
ausgeliefert. Plugins unter der GPL sind ausgeschlossen, ein Test prüft das.

## Vor der ersten Veröffentlichung noch zu erledigen

- Vollständige Lizenztexte beilegen (LGPL-2.1, LGPL-3.0, GPL-3.0)
- Zu jeder Binärversion den passenden Quellcode der LGPL-Bibliotheken bereitstellen
- Weitere in Qt und den libVLC-Plugins enthaltene Komponenten vollständig auflisten
