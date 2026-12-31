#include "ui/Theme.h"

#include <QApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QProxyStyle>
#include <QStyleHints>
#include <QStyleOption>

#include <algorithm>
#include <cmath>

namespace {

Theme::Colors light{
    .window = "#f3f5f8", .surface = "#ffffff", .hover = "#f3f5f8", .pressed = "#e9edf2",
    .border = "#d6dbe4", .strongBorder = "#aab3c2", .text = "#1c222c", .mutedText = "#667085",
    .emptyTile = "#e9edf2", .accent = {}, .onAccent = {}, .accentHover = {}, .selected = {},
    .selectedText = {}, .notice = "#fff6e5", .noticeBorder = "#f0c36d", .problem = "#b3121d",
};
Theme::Colors dark{
    .window = "#0f1319", .surface = "#1a202a", .hover = "#242c38", .pressed = "#2c3543",
    .border = "#303a49", .strongBorder = "#4b586c", .text = "#e8ecf2", .mutedText = "#98a3b5",
    .emptyTile = "#1a202a", .accent = {}, .onAccent = {}, .accentHover = {}, .selected = {},
    .selectedText = {}, .notice = "#3a2e14", .noticeBorder = "#8a6a24", .problem = "#ff8f95",
};
const Theme::Colors *current = &light;

QColor mixed(const QColor &a, const QColor &b, double share)
{
    const auto part = [&](int x, int y) { return qRound(x + (y - x) * share); };
    return QColor(part(a.red(), b.red()), part(a.green(), b.green()), part(a.blue(), b.blue()));
}

// How well two colours can be told apart, from 1 to 21 (WCAG 2).
double contrast(const QColor &a, const QColor &b)
{
    const auto luminance = [](const QColor &color) {
        const auto linear = [](double v) {
            return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF())
            + 0.0722 * linear(color.blueF());
    };
    const auto [low, high] = std::minmax({luminance(a), luminance(b)});
    return (high + 0.05) / (low + 0.05);
}

// Any colour can be chosen, so what is written on it or in it has to adapt.
void setAccent(Theme::Colors &colors, const QColor &accent, const QColor &strongest)
{
    const QColor ink(0x1c, 0x22, 0x2c);
    colors.accent = accent;
    colors.onAccent = contrast(accent, Qt::white) >= 3 ? QColor(Qt::white) : ink;
    colors.accentHover = mixed(accent, colors.onAccent == ink ? Qt::white : Qt::black, 0.14);
    colors.selected = mixed(colors.surface, accent, strongest == Qt::white ? 0.25 : 0.09);
    colors.selectedText = accent;
    for (int i = 0; i < 20 && contrast(colors.selectedText, colors.selected) < 6; ++i)
        colors.selectedText = mixed(colors.selectedText, strongest, 0.12);
}

class GlyphEngine : public QIconEngine
{
public:
    GlyphEngine(Theme::Glyph glyph, Theme::Glyph checked, bool white)
        : m_glyph(glyph), m_checked(checked), m_white(white)
    {
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        const bool on = state == QIcon::On;
        QFont font(QStringLiteral("Segoe MDL2 Assets"));
        font.setPixelSize(std::min(rect.width(), rect.height()));
        painter->save();
        painter->setRenderHint(QPainter::TextAntialiasing);
        painter->setFont(font);
        painter->setPen(m_white                 ? QColor(Qt::white)
                        : mode == QIcon::Disabled ? current->strongBorder
                        : on                      ? current->selectedText
                                                  : current->text);
        painter->drawText(rect, Qt::AlignCenter,
                          QString(QChar(char16_t(on ? m_checked : m_glyph))));
        painter->restore();
    }
    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap result(size);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        paint(&painter, result.rect(), mode, state);
        return result;
    }
    QIconEngine *clone() const override { return new GlyphEngine(*this); }

private:
    Theme::Glyph m_glyph;
    Theme::Glyph m_checked;
    bool m_white;
};

// Fusion draws the box of an unchecked check box almost invisibly on dark backgrounds.
class Style : public QProxyStyle
{
public:
    Style() : QProxyStyle(QStringLiteral("Fusion")) {}

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                       const QWidget *widget) const override
    {
        if (element != PE_IndicatorCheckBox) {
            QProxyStyle::drawPrimitive(element, option, painter, widget);
            return;
        }
        const bool on = option->state & State_On;
        const QColor accent = current->accent;
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(on || (option->state & State_HasFocus) ? accent : current->strongBorder);
        painter->setBrush(on ? accent : current->surface);
        const QRectF box = QRectF(option->rect).adjusted(0.5, 0.5, -0.5, -0.5);
        painter->drawRoundedRect(box, 3, 3);
        if (on) {
            painter->setPen(QPen(current->onAccent, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const auto at = [&](double x, double y) {
                return QPointF(box.left() + x * box.width(), box.top() + y * box.height());
            };
            painter->drawPolyline(QPolygonF({at(0.22, 0.52), at(0.42, 0.72), at(0.78, 0.30)}));
        }
        painter->restore();
    }
};

constexpr auto styleTemplate = R"(
QMainWindow, QDialog { background: @window; }
QToolTip { background: @surface; color: @text; border: 1px solid @border; padding: 4px 7px; }

QToolBar { background: @surface; border: none; border-top: 3px solid @accent;
           border-bottom: 1px solid @border; padding: 8px 10px; spacing: 6px; }
QToolBar QLabel#title { font-size: 12pt; font-weight: 600; }

QPushButton, QToolBar QToolButton, QWidget#sceneBar QToolButton, QWidget#ptz QToolButton {
    background: @surface; color: @text; border: 1px solid @border; border-radius: 8px;
    padding: 6px 11px; font-weight: 600; }
QPushButton:hover, QToolBar QToolButton:hover, QWidget#sceneBar QToolButton:hover,
QWidget#ptz QToolButton:hover {
    background: @hover; border-color: @strongBorder; }
QPushButton:pressed, QToolBar QToolButton:pressed, QWidget#sceneBar QToolButton:pressed {
    background: @pressed; }
QToolBar QToolButton { padding: 6px 8px; }
QToolBar QToolButton#narrow { padding: 6px 5px; }
QWidget#ptz QToolButton#allPresets { padding: 2px 8px; font-size: 9pt; }
QWidget#ptz QToolButton#allPresets:checked { background: @selected; color: @selectedText;
                                             border-color: @accent; }
QScrollArea#presets, QWidget#presetList { background: transparent; }
QWidget#presetList QPushButton { padding: 2px 6px; font-weight: normal; }
QWidget#ptz QToolButton { padding: 0; font-size: 12pt; }
QWidget#ptz QToolButton:pressed { background: @selected; color: @selectedText;
                                  border-color: @accent; }
QPushButton:focus { border-color: @accent; }
QToolBar QToolButton:checked { background: @selected; color: @selectedText;
                               border-color: @accent; }
QPushButton:disabled, QToolBar QToolButton:disabled { color: @strongBorder; }
QPushButton:default, QPushButton#primary { background: @accent; color: @onAccent;
                                          border-color: @accentHover; }
QPushButton:default:hover, QPushButton#primary:hover { background: @accentHover; }
QPushButton:default:disabled { background: @pressed; color: @mutedText; border-color: @border; }

QTabBar { background: transparent; }
QTabBar::tab { background: @surface; color: @text; border: 1px solid @border; border-radius: 8px;
               padding: 6px 14px; margin-right: 6px; font-weight: 600; }
QTabBar::scroller { width: 68px; }
QTabBar::tear { width: 0; image: none; }
QWidget#sceneBar QTabBar QToolButton { padding: 0; margin: 0 0 0 4px; }
QTabBar::tab:hover { border-color: @strongBorder; }
QTabBar::tab:selected { background: @selected; color: @selectedText; border-color: @accent; }

QTreeWidget { background: @surface; border: 1px solid @border; border-radius: 10px; padding: 6px;
              outline: none; selection-background-color: transparent; }
QTreeWidget::item { padding: 5px 4px; border-radius: 6px; }
QTreeWidget::item:hover { background: @hover; }
QTreeWidget::item:selected { background: @selected; color: @selectedText; }

QMenu { background: @surface; color: @text; border: 1px solid @border; padding: 5px; }
QMenu::item { padding: 6px 26px 6px 26px; border-radius: 5px; }
QMenu::item:selected { background: @selected; color: @selectedText; }
QMenu::item:disabled { color: @strongBorder; }
QMenu::separator { height: 1px; background: @border; margin: 5px 8px; }

QDialog > QLineEdit { background: @surface; color: @text; border: 1px solid @strongBorder;
                      border-radius: 6px; padding: 6px 8px; }
QDialog > QLineEdit:focus { border-color: @accent; }

QLabel#message { background: @notice; border: 1px solid @noticeBorder; border-radius: 8px;
                 padding: 8px; }
QLabel#status, QLabel#countdown, QLabel#hint { color: @mutedText; }
QLabel#problem { color: @problem; }
QSplitter::handle { background: transparent; }
)";

QString styleSheet(const Theme::Colors &c)
{
    // Longer names first, because "@border" must not match inside "@borderX" and the like.
    const std::pair<const char *, QColor> values[] = {
        {"@selectedText", c.selectedText}, {"@strongBorder", c.strongBorder},
        {"@noticeBorder", c.noticeBorder}, {"@mutedText", c.mutedText},
        {"@selected", c.selected},         {"@surface", c.surface},
        {"@problem", c.problem},           {"@pressed", c.pressed},
        {"@accentHover", c.accentHover},   {"@accent", c.accent},
        {"@onAccent", c.onAccent},
        {"@window", c.window},             {"@border", c.border},
        {"@notice", c.notice},             {"@hover", c.hover},
        {"@text", c.text},
    };
    QString result = QString::fromUtf8(styleTemplate);
    for (const auto &[name, color] : values)
        result.replace(QLatin1String(name), color.name());
    return result;
}

QPalette palette(const Theme::Colors &c)
{
    // Derives the shades for frames and disabled parts from these two.
    QPalette result(c.surface, c.window);
    for (const auto group : {QPalette::Active, QPalette::Inactive}) {
        for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText,
                                QPalette::ToolTipText})
            result.setColor(group, role, c.text);
    }
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        result.setColor(QPalette::Disabled, role, c.strongBorder);
    result.setColor(QPalette::Base, c.surface);
    result.setColor(QPalette::AlternateBase, c.window);
    result.setColor(QPalette::ToolTipBase, c.surface);
    result.setColor(QPalette::PlaceholderText, c.mutedText);
    result.setColor(QPalette::Highlight, c.accent);
    result.setColor(QPalette::HighlightedText, c.onAccent);
    result.setColor(QPalette::Link, c.selectedText);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    result.setColor(QPalette::Accent, c.accent);
#endif
    return result;
}

} // namespace

const Theme::Colors &Theme::colors() { return *current; }

QIcon Theme::icon(Glyph glyph, Glyph checked)
{
    return QIcon(new GlyphEngine(glyph, checked, false));
}

QIcon Theme::whiteIcon(Glyph glyph) { return QIcon(new GlyphEngine(glyph, glyph, true)); }

void Theme::apply(Settings::Design design, const QColor &accent)
{
    using Design = Settings::Design;
    static Design chosen;
    static QColor chosenAccent;
    static bool busyApplying = false;
    static bool watching = false;
    if (busyApplying)
        return;
    busyApplying = true;
    chosen = design;
    chosenAccent = accent;
    setAccent(light, accent, Qt::black);
    setAccent(dark, accent, Qt::white);

    QStyleHints *hints = QGuiApplication::styleHints();
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // Also colours the title bar.
    hints->setColorScheme(design == Design::Dark    ? Qt::ColorScheme::Dark
                          : design == Design::Light ? Qt::ColorScheme::Light
                                                    : Qt::ColorScheme::Unknown);
#endif
    const bool useDark = design == Design::Dark
        || (design == Design::System && hints->colorScheme() == Qt::ColorScheme::Dark);
    current = useDark ? &dark : &light;

    if (!watching) {
        watching = true;
        QApplication::setStyle(new Style);
        QApplication::setFont(QFont(QStringLiteral("Segoe UI"), 10));
        // Windows switches between light and dark while the program is running.
        QObject::connect(hints, &QStyleHints::colorSchemeChanged, qApp, [] {
            if (chosen == Design::System)
                apply(chosen, chosenAccent);
        });
    }
    QApplication::setPalette(palette(*current));
    qApp->setStyleSheet(styleSheet(*current));
    busyApplying = false;
}
