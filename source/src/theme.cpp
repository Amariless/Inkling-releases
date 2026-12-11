#include "theme.h"

#include <QApplication>
#include <QFont>
#include <QStyle>

namespace theme {

namespace {
Theme g_current;
}

QColor mix(const QColor &a, const QColor &b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

QString css(const QColor &c)
{
    return QStringLiteral("rgba(%1,%2,%3,%4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(c.alpha());
}

const QList<Theme> &all()
{
    static const QList<Theme> t = {
        {QStringLiteral("light"), QT_TRANSLATE_NOOP("Inkling", "Light"), false,
         QColor(QRgb(0xf3f3f5)), QColor(QRgb(0xffffff)), QColor(QRgb(0xfbfbfc)), QColor(QRgb(0x1d1d1f)), QColor(QRgb(0x6e6e73)), QColor(QRgb(0xe2e2e6)), QColor(QRgb(0x2f6fed))},
        {QStringLiteral("dark"), QT_TRANSLATE_NOOP("Inkling", "Dark"), true,
         QColor(QRgb(0x1c1c1e)), QColor(QRgb(0x252528)), QColor(QRgb(0x2c2c30)), QColor(QRgb(0xe8e8ea)), QColor(QRgb(0x9a9aa0)), QColor(QRgb(0x36363b)), QColor(QRgb(0x5b8cff))},
        {QStringLiteral("paper"), QT_TRANSLATE_NOOP("Inkling", "Paper"), false,
         QColor(QRgb(0xece4d4)), QColor(QRgb(0xf8f3e8)), QColor(QRgb(0xf6f0e3)), QColor(QRgb(0x3b3226)), QColor(QRgb(0x7d6f5c)), QColor(QRgb(0xdcd1bc)), QColor(QRgb(0xb8652a))},
        {QStringLiteral("solarized"), QT_TRANSLATE_NOOP("Inkling", "Solarized"), false,
         QColor(QRgb(0xeee8d5)), QColor(QRgb(0xfdf6e3)), QColor(QRgb(0xf7f0dc)), QColor(QRgb(0x4b5d63)), QColor(QRgb(0x839496)), QColor(QRgb(0xe0d9c3)), QColor(QRgb(0x268bd2))},
        {QStringLiteral("mint"), QT_TRANSLATE_NOOP("Inkling", "Mint"), false,
         QColor(QRgb(0xe8f1ed)), QColor(QRgb(0xf8fcfa)), QColor(QRgb(0xf2f8f5)), QColor(QRgb(0x1f2d27)), QColor(QRgb(0x5f746b)), QColor(QRgb(0xd3e3db)), QColor(QRgb(0x15936b))},
        {QStringLiteral("nord"), QT_TRANSLATE_NOOP("Inkling", "Nord"), true,
         QColor(QRgb(0x2a303b)), QColor(QRgb(0x323946)), QColor(QRgb(0x3a4250)), QColor(QRgb(0xe5e9f0)), QColor(QRgb(0x9aa5b8)), QColor(QRgb(0x434c5e)), QColor(QRgb(0x88c0d0))},
        {QStringLiteral("dusk"), QT_TRANSLATE_NOOP("Inkling", "Dusk"), true,
         QColor(QRgb(0x191724)), QColor(QRgb(0x1f1d2e)), QColor(QRgb(0x26233a)), QColor(QRgb(0xe0def4)), QColor(QRgb(0x908caa)), QColor(QRgb(0x393552)), QColor(QRgb(0xc4a7e7))},
        {QStringLiteral("midnight"), QT_TRANSLATE_NOOP("Inkling", "Midnight"), true,
         QColor(QRgb(0x000000)), QColor(QRgb(0x0b0b0d)), QColor(QRgb(0x151518)), QColor(QRgb(0xd6d6da)), QColor(QRgb(0x8a8a92)), QColor(QRgb(0x232328)), QColor(QRgb(0x7aa2f7))},
    };
    return t;
}

const Theme &byId(const QString &id)
{
    for (const Theme &t : all())
        if (t.id == id)
            return t;
    return all().first();
}

const Theme &current()
{
    if (g_current.id.isEmpty())
        g_current = all().first();
    return g_current;
}

QColor systemAccent()
{
    // Read once, before the first apply() replaces the application palette.
    static const QColor c = [] {
        const QPalette p = QGuiApplication::palette();
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        const QColor a = p.color(QPalette::Accent);
        if (a.isValid())
            return a;
#endif
        return p.color(QPalette::Highlight);
    }();
    return c;
}

Theme resolve(const QString &id, const QString &light, const QString &dark, const QString &accent, bool systemDark)
{
    Theme t = id == u"system" ? byId(systemDark ? dark : light) : byId(id);
    const QColor a = accent == u"system" ? systemAccent() : QColor(accent);
    if (!accent.isEmpty() && a.isValid())
        t.accent = a;
    return t;
}

void apply(const Theme &t, int uiFontSize)
{
    g_current = t;
    QPalette p;
    const QColor sel = t.selection();
    for (QPalette::ColorGroup g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        p.setColor(g, QPalette::Window, t.surface);
        p.setColor(g, QPalette::WindowText, t.text);
        p.setColor(g, QPalette::Base, t.editor);
        p.setColor(g, QPalette::AlternateBase, t.chrome);
        p.setColor(g, QPalette::Text, t.text);
        p.setColor(g, QPalette::Button, t.surface);
        p.setColor(g, QPalette::ButtonText, t.text);
        p.setColor(g, QPalette::BrightText, t.accentText());
        p.setColor(g, QPalette::ToolTipBase, t.surface);
        p.setColor(g, QPalette::ToolTipText, t.text);
        p.setColor(g, QPalette::PlaceholderText, t.muted);
        p.setColor(g, QPalette::Highlight, sel);
        p.setColor(g, QPalette::HighlightedText, t.text);
        p.setColor(g, QPalette::Link, t.accent);
        p.setColor(g, QPalette::LinkVisited, t.accent);
        p.setColor(g, QPalette::Light, mix(t.surface, Qt::white, 0.15));
        p.setColor(g, QPalette::Midlight, mix(t.surface, t.border, 0.5));
        p.setColor(g, QPalette::Mid, t.border);
        p.setColor(g, QPalette::Dark, mix(t.border, t.text, 0.25));
        p.setColor(g, QPalette::Shadow, QColor(0, 0, 0, 80));
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        p.setColor(g, QPalette::Accent, t.accent);
#endif
    }
    for (QPalette::ColorRole r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, r, t.muted);
    QApplication::setPalette(p);

    if (uiFontSize > 0) {
        QFont f = QApplication::font();
        f.setPointSize(uiFontSize);
        QApplication::setFont(f);
    }

    const QString text = css(t.text), muted = css(t.muted), border = css(t.border), accent = css(t.accent);
    const QString surface = css(t.surface), editor = css(t.editor), chrome = css(t.chrome), hover = css(t.hover());
    QColor handle = t.text;
    handle.setAlphaF(0.22);
    QColor handleHover = t.text;
    handleHover.setAlphaF(0.4);

    QString s = QStringLiteral(R"(
QToolTip { background: %surface; color: %text; border: 1px solid %border; border-radius: 6px; padding: 4px 8px; }
QMenuBar { background: transparent; color: %text; border: none; spacing: 0px; }
QMenuBar::item { padding: 5px 9px; border-radius: 6px; background: transparent; }
QMenuBar::item:selected, QMenuBar::item:pressed { background: %hover; }
QMenu { background: %surface; color: %text; border: 1px solid %border; border-radius: 9px; padding: 5px; }
QMenu::item { padding: 6px 26px 6px 28px; border-radius: 6px; background: transparent; }
QMenu::item:selected { background: %hover; }
QMenu::item:disabled { color: %muted; }
QMenu::separator { height: 1px; background: %border; margin: 5px 8px; }
QMenu::indicator { width: 14px; height: 14px; left: 8px; }
QMenu::right-arrow { right: 8px; }
QScrollBar:vertical { background: transparent; width: 14px; margin: 0; }
QScrollBar:horizontal { background: transparent; height: 14px; margin: 0; }
QScrollBar::handle:vertical { background: %handle; min-height: 36px; border-radius: 2px; margin: 3px 3px 3px 7px; }
QScrollBar::handle:horizontal { background: %handle; min-width: 36px; border-radius: 2px; margin: 7px 3px 3px 3px; }
QScrollBar::handle:vertical:hover { background: %handleHover; border-radius: 4px; margin: 3px 3px 3px 3px; }
QScrollBar::handle:horizontal:hover { background: %handleHover; border-radius: 4px; margin: 3px 3px 3px 3px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; background: none; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QSplitter#Split::handle { background: %border; }
QAbstractScrollArea::corner { background: transparent; }
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit#Field, QKeySequenceEdit {
    background: %editor; color: %text; border: 1px solid %border; border-radius: 6px; padding: 4px 8px;
    selection-background-color: %selection; selection-color: %text; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus { border: 1px solid %accent; }
QComboBox::drop-down { border: none; width: 22px; }
QSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 0; border: none; }
QComboBox QAbstractItemView { background: %surface; color: %text; border: 1px solid %border; selection-background-color: %hover; selection-color: %text; outline: 0; }
QPushButton { background: %surface; color: %text; border: 1px solid %border; border-radius: 6px; padding: 5px 14px; min-height: 18px; }
QPushButton:hover { background: %hover; }
QPushButton:pressed { background: %border; }
QPushButton:default { background: %accent; color: %accentText; border: 1px solid %accent; }
QPushButton:disabled { color: %muted; }
QToolButton { background: transparent; color: %text; border: none; border-radius: 6px; padding: 4px; }
QToolButton:hover { background: %hover; }
QToolButton:pressed, QToolButton:checked { background: %border; }
QToolButton::menu-indicator { image: none; width: 0; }
QListWidget, QTreeWidget, QTableWidget, QListView, QTreeView {
    background: %editor; color: %text; border: 1px solid %border; border-radius: 8px; outline: 0; }
QListWidget::item, QTreeWidget::item, QListView::item { padding: 5px 8px; border-radius: 5px; }
QListWidget::item:selected, QTreeWidget::item:selected, QListView::item:selected, QTableWidget::item:selected { background: %hover; color: %text; }
QListWidget::item:hover, QTreeWidget::item:hover { background: %hoverSoft; }
QHeaderView::section { background: %surface; color: %muted; border: none; border-bottom: 1px solid %border; padding: 5px 8px; }
QTableWidget { gridline-color: transparent; }
QDialog, QMessageBox, QInputDialog { background: %surface; }
QGroupBox { border: 1px solid %border; border-radius: 8px; margin-top: 14px; padding: 10px 8px 8px 8px; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: %muted; }
QCheckBox, QRadioButton { color: %text; spacing: 8px; }
QSlider::groove:horizontal { height: 4px; background: %border; border-radius: 2px; }
QSlider::handle:horizontal { width: 14px; height: 14px; margin: -5px 0; border-radius: 7px; background: %accent; }
#Header { background: %chrome; }
#UpdateNotice { color: %accent; padding: 3px 9px; border: 1px solid %accent; border-radius: 11px; font-weight: 600; }
#UpdateNotice:hover { background: %hover; }
#FormatBar { background: %editor; border-bottom: 1px solid %border; }
#StatusBar { background: %chrome; border-top: 1px solid %border; }
#StatusBar QToolButton { color: %muted; padding: 2px 8px; border-radius: 5px; }
#StatusBar QToolButton:hover { color: %text; background: %hover; }
#Outline { background: %editor; border: none; border-left: 1px solid %border; border-radius: 0; }
#Outline::item { padding: 4px 10px; }
#FindBar, #Palette { background: %surface; border: 1px solid %border; border-radius: 10px; }
#FindBar QLineEdit, #Palette QLineEdit { background: %editor; }
#Palette QListWidget { border: none; background: transparent; }
#Banner { background: %bannerBg; border-bottom: 1px solid %border; }
#Banner QLabel { color: %text; }
#PrefsNav { background: %chrome; border: none; border-right: 1px solid %border; border-radius: 0; padding: 6px; }
#PrefsNav::item { padding: 8px 12px; margin: 1px 0; }
#PrefsNav::item:selected { background: %hover; color: %text; }
#Hint { color: %muted; }
QTabBar QToolButton { background: %chrome; border-radius: 4px; }
)");
    QColor hoverSoft = t.hover();
    hoverSoft.setAlphaF(hoverSoft.alphaF() * 0.6);
    QColor banner = mix(t.editor, t.accent, 0.12);
    s.replace(QStringLiteral("%surface"), surface)
        .replace(QStringLiteral("%selection"), css(sel))
        .replace(QStringLiteral("%text"), text)
        .replace(QStringLiteral("%muted"), muted)
        .replace(QStringLiteral("%border"), border)
        .replace(QStringLiteral("%accentText"), css(t.accentText()))
        .replace(QStringLiteral("%accent"), accent)
        .replace(QStringLiteral("%editor"), editor)
        .replace(QStringLiteral("%chrome"), chrome)
        .replace(QStringLiteral("%hoverSoft"), css(hoverSoft))
        .replace(QStringLiteral("%hover"), hover)
        .replace(QStringLiteral("%handleHover"), css(handleHover))
        .replace(QStringLiteral("%handle"), css(handle))
        .replace(QStringLiteral("%bannerBg"), css(banner));
    qApp->setStyleSheet(s);
}

} // namespace theme

QColor Theme::hover() const
{
    QColor c = dark ? QColor(255, 255, 255) : QColor(0, 0, 0);
    c.setAlphaF(dark ? 0.08 : 0.06);
    return c;
}

QColor Theme::selection() const
{
    return theme::mix(editor, accent, dark ? 0.38 : 0.26);
}

QColor Theme::currentLine() const
{
    QColor c = dark ? QColor(255, 255, 255) : QColor(0, 0, 0);
    c.setAlphaF(dark ? 0.035 : 0.03);
    return c;
}

QColor Theme::match() const
{
    QColor c(0xf5, 0xc2, 0x2e);
    c.setAlphaF(dark ? 0.35 : 0.45);
    return c;
}

QColor Theme::matchCurrent() const
{
    QColor c(0xff, 0x8c, 0x1a);
    c.setAlphaF(dark ? 0.7 : 0.75);
    return c;
}

QColor Theme::accentText() const
{
    return accent.lightnessF() > 0.62 ? QColor(0x10, 0x10, 0x14) : QColor(Qt::white);
}
