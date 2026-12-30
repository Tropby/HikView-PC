#pragma once

#include "storage/Settings.h"

#include <QColor>
#include <QIcon>
#include <QSize>

// Colours, icons and style sheet of the whole program, in light and dark.
namespace Theme {

struct Colors
{
    QColor window;
    QColor surface; // buttons, lists, menus
    QColor hover;
    QColor pressed;
    QColor border;
    QColor strongBorder;
    QColor text;
    QColor mutedText;
    QColor emptyTile;
    // Follow from the colour chosen by the user:
    QColor accent;
    QColor onAccent;     // text on it
    QColor accentHover;
    QColor selected;     // a touch of it
    QColor selectedText;
    QColor notice;
    QColor noticeBorder;
    QColor problem;
};
const Colors &colors();

// These are the same in both designs.
inline constexpr QRgb tile = 0xff171c25;
inline constexpr QRgb badge = 0xff323b4a;
inline constexpr QRgb good = 0xff22b45c;
inline constexpr QRgb recording = 0xff3f82c9;
inline constexpr QRgb busy = 0xfff0a020;
inline constexpr QRgb bad = 0xffe5484d;

// Code points of the icon font that comes with Windows 10 and 11.
enum class Glyph : char16_t {
    Menu = 0xe700,
    Add = 0xe710,
    Settings = 0xe713,
    Search = 0xe721,
    Camera = 0xe722,
    Refresh = 0xe72c,
    Lock = 0xe72e,
    FullScreen = 0xe740,
    Mute = 0xe74f,
    Volume = 0xe767,
    Play = 0xe768,
    Pause = 0xe769,
    PreviousFrame = 0xe892,
    NextFrame = 0xe893,
    Left = 0xe76b,
    Right = 0xe76c,
};
// Wider than the glyph, which keeps it apart from the text beside it.
inline constexpr QSize iconSize{24, 16};
// The icons follow the design by themselves.
QIcon icon(Glyph glyph, Glyph checked);
inline QIcon icon(Glyph glyph) { return icon(glyph, glyph); }
QIcon whiteIcon(Glyph glyph);

// Can be called again at any time to change the design.
void apply(Settings::Design design, const QColor &accent = Settings::defaultAccent());

} // namespace Theme
