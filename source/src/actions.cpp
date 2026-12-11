#include "actions.h"
#include "settings.h"

#include <QtGlobal>

namespace actions {

const QList<ActionDef> &all()
{
    static const QList<ActionDef> defs = {
        // File
        {"file.newTab", QT_TRANSLATE_NOOP("Inkling", "New tab"), "Ctrl+N;Ctrl+T"},
        {"file.newWindow", QT_TRANSLATE_NOOP("Inkling", "New window"), "Ctrl+Shift+N"},
        {"file.open", QT_TRANSLATE_NOOP("Inkling", "Open…"), "Ctrl+O"},
        {"file.reopenClosed", QT_TRANSLATE_NOOP("Inkling", "Reopen closed tab"), "Ctrl+Shift+T"},
        {"file.save", QT_TRANSLATE_NOOP("Inkling", "Save"), "Ctrl+S"},
        {"file.saveAs", QT_TRANSLATE_NOOP("Inkling", "Save as…"), "Ctrl+Shift+S"},
        {"file.duplicate", QT_TRANSLATE_NOOP("Inkling", "Duplicate tab"), "Ctrl+D"},
        {"file.saveAll", QT_TRANSLATE_NOOP("Inkling", "Save all"), "Ctrl+Alt+Shift+S"},
        {"file.reload", QT_TRANSLATE_NOOP("Inkling", "Reload from disk"), ""},
        {"file.rename", QT_TRANSLATE_NOOP("Inkling", "Rename…"), "F2"},
        {"file.history", QT_TRANSLATE_NOOP("Inkling", "Version history…"), "Ctrl+Shift+H"},
        {"file.print", QT_TRANSLATE_NOOP("Inkling", "Print…"), "Ctrl+P"},
        {"file.exportHtml", QT_TRANSLATE_NOOP("Inkling", "Export as HTML…"), ""},
        {"file.exportPdf", QT_TRANSLATE_NOOP("Inkling", "Export as PDF…"), ""},
        {"file.exportPandoc", QT_TRANSLATE_NOOP("Inkling", "Export with Pandoc…"), ""},
        {"file.showInFolder", QT_TRANSLATE_NOOP("Inkling", "Show in folder"), ""},
        {"file.copyPath", QT_TRANSLATE_NOOP("Inkling", "Copy file path"), ""},
        {"file.closeTab", QT_TRANSLATE_NOOP("Inkling", "Close tab"), "Ctrl+W;Ctrl+F4"},
        {"file.closeWindow", QT_TRANSLATE_NOOP("Inkling", "Close window"), "Ctrl+Shift+W"},
        {"file.quit", QT_TRANSLATE_NOOP("Inkling", "Quit"), "Ctrl+Q"},
        // Edit
        {"edit.undo", QT_TRANSLATE_NOOP("Inkling", "Undo"), "Ctrl+Z"},
        {"edit.redo", QT_TRANSLATE_NOOP("Inkling", "Redo"), "Ctrl+Y;Ctrl+Shift+Z"},
        {"edit.cut", QT_TRANSLATE_NOOP("Inkling", "Cut"), "Ctrl+X"},
        {"edit.copy", QT_TRANSLATE_NOOP("Inkling", "Copy"), "Ctrl+C"},
        {"edit.paste", QT_TRANSLATE_NOOP("Inkling", "Paste"), "Ctrl+V"},
        {"edit.pastePlain", QT_TRANSLATE_NOOP("Inkling", "Paste as plain text"), "Ctrl+Shift+V"},
        {"edit.selectAll", QT_TRANSLATE_NOOP("Inkling", "Select all"), "Ctrl+A"},
        {"edit.find", QT_TRANSLATE_NOOP("Inkling", "Find…"), "Ctrl+F"},
        {"edit.findNext", QT_TRANSLATE_NOOP("Inkling", "Find next"), "F3"},
        {"edit.findPrev", QT_TRANSLATE_NOOP("Inkling", "Find previous"), "Shift+F3"},
        {"edit.findAll", QT_TRANSLATE_NOOP("Inkling", "Find in all tabs…"), "Ctrl+Alt+F"},
        {"edit.replace", QT_TRANSLATE_NOOP("Inkling", "Replace…"), "Ctrl+H"},
        {"edit.gotoLine", QT_TRANSLATE_NOOP("Inkling", "Go to line…"), "Ctrl+G"},
        {"edit.duplicateLine", QT_TRANSLATE_NOOP("Inkling", "Duplicate line"), "Ctrl+Shift+D"},
        {"edit.deleteLine", QT_TRANSLATE_NOOP("Inkling", "Delete line"), "Ctrl+Shift+K"},
        {"edit.moveUp", QT_TRANSLATE_NOOP("Inkling", "Move line up"), "Alt+Up"},
        {"edit.moveDown", QT_TRANSLATE_NOOP("Inkling", "Move line down"), "Alt+Down"},
        {"edit.addCursorAbove", QT_TRANSLATE_NOOP("Inkling", "Add cursor above"), "Ctrl+Alt+Up"},
        {"edit.addCursorBelow", QT_TRANSLATE_NOOP("Inkling", "Add cursor below"), "Ctrl+Alt+Down"},
        {"edit.selectOccurrences", QT_TRANSLATE_NOOP("Inkling", "Select all occurrences"), "Ctrl+Shift+L"},
        {"edit.sortAsc", QT_TRANSLATE_NOOP("Inkling", "Sort lines A→Z"), ""},
        {"edit.sortDesc", QT_TRANSLATE_NOOP("Inkling", "Sort lines Z→A"), ""},
        {"edit.unique", QT_TRANSLATE_NOOP("Inkling", "Remove duplicate lines"), ""},
        {"edit.upper", QT_TRANSLATE_NOOP("Inkling", "UPPERCASE"), "Ctrl+Shift+U"},
        {"edit.lower", QT_TRANSLATE_NOOP("Inkling", "lowercase"), "Ctrl+U"},
        {"edit.title", QT_TRANSLATE_NOOP("Inkling", "Title Case"), ""},
        {"edit.insertDate", QT_TRANSLATE_NOOP("Inkling", "Insert date and time"), "F5"},
        {"edit.preferences", QT_TRANSLATE_NOOP("Inkling", "Preferences…"), "Ctrl+,"},
        // Format
        {"format.paragraph", QT_TRANSLATE_NOOP("Inkling", "Normal text"), "Ctrl+Alt+0", true},
        {"format.h1", QT_TRANSLATE_NOOP("Inkling", "Heading 1"), "Ctrl+1", true},
        {"format.h2", QT_TRANSLATE_NOOP("Inkling", "Heading 2"), "Ctrl+2", true},
        {"format.h3", QT_TRANSLATE_NOOP("Inkling", "Heading 3"), "Ctrl+3", true},
        {"format.h4", QT_TRANSLATE_NOOP("Inkling", "Heading 4"), "Ctrl+4", true},
        {"format.h5", QT_TRANSLATE_NOOP("Inkling", "Heading 5"), "Ctrl+5", true},
        {"format.h6", QT_TRANSLATE_NOOP("Inkling", "Heading 6"), "Ctrl+6", true},
        {"format.bold", QT_TRANSLATE_NOOP("Inkling", "Bold"), "Ctrl+B", true},
        {"format.italic", QT_TRANSLATE_NOOP("Inkling", "Italic"), "Ctrl+I", true},
        {"format.strike", QT_TRANSLATE_NOOP("Inkling", "Strikethrough"), "Ctrl+Shift+X", true},
        {"format.code", QT_TRANSLATE_NOOP("Inkling", "Inline code"), "Ctrl+E", true},
        {"format.link", QT_TRANSLATE_NOOP("Inkling", "Link"), "Ctrl+K"},
        {"format.bullets", QT_TRANSLATE_NOOP("Inkling", "Bulleted list"), "Ctrl+Shift+8", true},
        {"format.numbers", QT_TRANSLATE_NOOP("Inkling", "Numbered list"), "Ctrl+Shift+7", true},
        {"format.tasks", QT_TRANSLATE_NOOP("Inkling", "Checklist"), "Ctrl+Shift+9", true},
        {"format.indent", QT_TRANSLATE_NOOP("Inkling", "Increase indent"), "Ctrl+]"},
        {"format.outdent", QT_TRANSLATE_NOOP("Inkling", "Decrease indent"), "Ctrl+["},
        {"format.quote", QT_TRANSLATE_NOOP("Inkling", "Quote"), "Ctrl+Shift+.", true},
        {"format.codeBlock", QT_TRANSLATE_NOOP("Inkling", "Code block"), "Ctrl+Shift+E", true},
        {"format.rule", QT_TRANSLATE_NOOP("Inkling", "Horizontal line"), ""},
        {"format.table", QT_TRANSLATE_NOOP("Inkling", "Insert table"), ""},
        {"format.image", QT_TRANSLATE_NOOP("Inkling", "Insert image…"), ""},
        {"format.clear", QT_TRANSLATE_NOOP("Inkling", "Clear formatting"), "Ctrl+Space"},
        {"format.richMode", QT_TRANSLATE_NOOP("Inkling", "Formatted text (Markdown)"), "", true},
        // View
        {"view.zoomIn", QT_TRANSLATE_NOOP("Inkling", "Zoom in"), "Ctrl++;Ctrl+="},
        {"view.zoomOut", QT_TRANSLATE_NOOP("Inkling", "Zoom out"), "Ctrl+-"},
        {"view.zoomReset", QT_TRANSLATE_NOOP("Inkling", "Reset zoom"), "Ctrl+0"},
        {"view.wordWrap", QT_TRANSLATE_NOOP("Inkling", "Word wrap"), "Alt+Z", true},
        {"view.lineNumbers", QT_TRANSLATE_NOOP("Inkling", "Line numbers"), "", true},
        {"view.readingWidth", QT_TRANSLATE_NOOP("Inkling", "Reading margins"), "", true},
        {"view.formatBar", QT_TRANSLATE_NOOP("Inkling", "Formatting bar"), "", true},
        {"view.statusBar", QT_TRANSLATE_NOOP("Inkling", "Status bar"), "", true},
        {"view.dimSentence", QT_TRANSLATE_NOOP("Inkling", "Dim all but the current sentence"), "", true},
        {"view.dimParagraph", QT_TRANSLATE_NOOP("Inkling", "Dim all but the current paragraph"), "", true},
        {"view.typewriter", QT_TRANSLATE_NOOP("Inkling", "Typewriter scrolling"), "", true},
        {"view.split", QT_TRANSLATE_NOOP("Inkling", "Split view"), "Ctrl+\\", true},
        {"view.outline", QT_TRANSLATE_NOOP("Inkling", "Outline"), "Ctrl+Shift+O", true},
        {"view.fullscreen", QT_TRANSLATE_NOOP("Inkling", "Full screen"), "F11", true},
        {"view.focus", QT_TRANSLATE_NOOP("Inkling", "Focus mode"), "Ctrl+Shift+F", true},
        {"view.onTop", QT_TRANSLATE_NOOP("Inkling", "Always on top"), "", true},
        {"view.palette", QT_TRANSLATE_NOOP("Inkling", "Command palette…"), "Ctrl+Shift+P;F1"},
        // Tabs
        {"tabs.next", QT_TRANSLATE_NOOP("Inkling", "Next tab"), "Ctrl+Tab;Ctrl+PgDown"},
        {"tabs.prev", QT_TRANSLATE_NOOP("Inkling", "Previous tab"), "Ctrl+Shift+Tab;Ctrl+PgUp"},
        {"tabs.pin", QT_TRANSLATE_NOOP("Inkling", "Pin tab"), "", true},
        {"tabs.1", QT_TRANSLATE_NOOP("Inkling", "Go to tab 1"), "Alt+1"},
        {"tabs.2", QT_TRANSLATE_NOOP("Inkling", "Go to tab 2"), "Alt+2"},
        {"tabs.3", QT_TRANSLATE_NOOP("Inkling", "Go to tab 3"), "Alt+3"},
        {"tabs.4", QT_TRANSLATE_NOOP("Inkling", "Go to tab 4"), "Alt+4"},
        {"tabs.5", QT_TRANSLATE_NOOP("Inkling", "Go to tab 5"), "Alt+5"},
        {"tabs.6", QT_TRANSLATE_NOOP("Inkling", "Go to tab 6"), "Alt+6"},
        {"tabs.7", QT_TRANSLATE_NOOP("Inkling", "Go to tab 7"), "Alt+7"},
        {"tabs.8", QT_TRANSLATE_NOOP("Inkling", "Go to tab 8"), "Alt+8"},
        {"tabs.9", QT_TRANSLATE_NOOP("Inkling", "Go to last tab"), "Alt+9"},
        // Help
        {"help.shortcuts", QT_TRANSLATE_NOOP("Inkling", "Keyboard shortcuts"), ""},
        {"help.updates", QT_TRANSLATE_NOOP("Inkling", "Check for updates…"), ""},
        {"help.about", QT_TRANSLATE_NOOP("Inkling", "About Inkling"), ""},
    };
    return defs;
}

const ActionDef *find(const QString &id)
{
    for (const ActionDef &d : all())
        if (id == QLatin1String(d.id))
            return &d;
    return nullptr;
}

QList<QKeySequence> fromText(const QString &text)
{
    QList<QKeySequence> out;
    for (const QString &part : text.split(u';', Qt::SkipEmptyParts)) {
        const QKeySequence k = QKeySequence::fromString(part.trimmed(), QKeySequence::PortableText);
        if (!k.isEmpty())
            out << k;
    }
    return out;
}

QString toText(const QList<QKeySequence> &seqs)
{
    QStringList parts;
    for (const QKeySequence &k : seqs)
        parts << k.toString(QKeySequence::PortableText);
    return parts.join(u';');
}

QList<QKeySequence> defaults(const QString &id)
{
    const ActionDef *d = find(id);
    return d ? fromText(QLatin1String(d->keys)) : QList<QKeySequence>();
}

QList<QKeySequence> shortcuts(const QString &id)
{
    auto it = cfg().shortcuts.constFind(id);
    if (it != cfg().shortcuts.cend())
        return fromText(*it);
    return defaults(id);
}

} // namespace actions
