// Small vector icons drawn with QPainter in the current theme colour. This
// avoids loading the SVG plugin at startup and keeps icons crisp at any DPI.
#pragma once

#include <QColor>
#include <QIcon>

enum class Icon {
    Close, Minimize, Maximize, Restore, Plus, Pin, ChevronUp, ChevronDown, ChevronRight, ChevronLeft,
    Search, Replace, Bold, Italic, Strike, Code, Link, ListBullet, ListNumber, ListTask,
    Quote, CodeBlock, Rule, ClearFormat, Outline, MatchCase, WholeWord, Regex, Dot, Menu,
    Ring, NewFile, NewWindow, Open, Save, SaveAs, SaveAll, Reload, Rename, History, Print, Pdf,
    Folder, CopyPath, Quit, Undo, Redo, Cut, Copy, Paste, PastePlain, SelectAll, ArrowUp, ArrowDown,
    GotoLine, Duplicate, Trash, Sort, Case, Calendar, Gear, Heading, Paragraph, Indent, Outdent,
    ZoomIn, ZoomOut, ZoomReset, Wrap, Fullscreen, Focus, Terminal, Keyboard, Info, Theme, Markdown,
    Window, TabNext, TabPrev, LayoutCentered, LayoutFull, LineNumbers, Table, Image, Update,
};

namespace icons {
QIcon get(Icon id, const QColor &color, int size = 16);
void paint(class QPainter *p, Icon id, const QRectF &r, const QColor &color);
void clearCache();
QIcon appIcon();
} // namespace icons
