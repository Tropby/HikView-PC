# Bibliotheken von Drittanbietern

*English: HikView-PC itself is MIT-licensed. The libraries below are used unmodified as separate DLLs
under their own licenses. The table links to the source code of exactly these versions; the license
texts are in the `licenses` folder.*

Der Quellcode von HikView-PC steht unter der MIT-Lizenz (siehe [LICENSE](LICENSE)). Die folgenden
Bibliotheken werden unverändert und als separate DLLs verwendet. Sie lassen sich gegen eigene,
kompatible Fassungen austauschen. Für sie gelten ihre eigenen Lizenzen.

| Bibliothek | Version | Lizenz | Quellcode |
| --- | --- | --- | --- |
| Qt (Core, Gui, Widgets, Network, Svg, Übersetzungen) | 6.10.0 | [LGPL-3.0](licenses/Qt_LGPL-3.0.txt) mit [GPL-3.0](licenses/Qt_GPL-3.0.txt) | [qt-everywhere-src-6.10.0](https://download.qt.io/archive/qt/6.10/6.10.0/single/) |
| libVLC und Plugins | 3.0.24 | [LGPL-2.1-or-later](licenses/libVLC_LGPL-2.1.txt) | [vlc-3.0.24](https://download.videolan.org/pub/videolan/vlc/3.0.24/) |
| LIVE555 (in `liblive555_plugin.dll`) | 2026.06.24 | [LGPL-3.0-or-later](licenses/LIVE555_LGPL-3.0.txt) mit [GPL-3.0](licenses/LIVE555_GPL-3.0.txt) | [live.2026.06.24](https://downloads.videolan.org/pub/contrib/live555/) |
| FFmpeg (in `libavcodec_plugin.dll`) | 8.1.2 | [LGPL-2.1-or-later](licenses/FFmpeg_LGPL-2.1.txt) | [ffmpeg-8.1.2](https://ffmpeg.org/releases/) |
| Laufzeit von GCC (`libgcc`, `libstdc++`) | 13.1.0 | [GPL-3.0](licenses/GCC-Runtime_GPL-3.0.txt) mit [Ausnahme](licenses/GCC-Runtime_Library-Exception-3.1.txt) | [gcc-13.1.0](https://ftp.gnu.org/gnu/gcc/gcc-13.1.0/) |
| winpthreads (`libwinpthread-1.dll`) | mit MinGW 13.1 | [MIT und BSD](licenses/winpthreads_MIT-BSD.txt) | [mingw-w64](https://github.com/mingw-w64/mingw-w64) |

Aus dem libVLC-Paket werden nur die in [cmake/LibVLC.cmake](cmake/LibVLC.cmake) aufgeführten Plugins
ausgeliefert. Plugins unter der GPL sind ausgeschlossen, ein Test prüft das.

In Qt sind weitere Komponenten enthalten; Qt führt sie in einer
[eigenen Liste](https://doc.qt.io/qt-6/licenses-used-in-qt.html). Welche Bibliotheken in den
libVLC-Plugins stecken und in welcher Version, steht im Ordner `contrib` des VLC-Quellcodes.

## Veröffentlichung

`release.cmd` packt die Lizenztexte mit in das ZIP des Programms und legt den Quellcode von Qt, VLC,
FFmpeg und LIVE555 in genau diesen Versionen als zweites ZIP daneben. Beide gehören an dasselbe
Release. Die Liste steht in [scripts/library-sources.txt](scripts/library-sources.txt).
